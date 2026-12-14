#include <type_traits>
#include "scene.h"
#include "assets.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <cctype>
#include <fstream>

static const float DEG = PI / 180.0f;

const char* serviceName(int id) {
    switch (id) {
        case WORKSPACE:   return "Workspace";
        case LIGHTING:    return "Lighting";
        case GAMESTORAGE: return "GameStorage";
        case GUI_SERVICE: return "GUI";
    }
    return "?";
}

const char* kindName(Kind k) {
    switch (k) {
        case Kind::Part:     return "PART";
        case Kind::Model:    return "MODEL";
        case Kind::Folder:   return "FOLDER";
        case Kind::Light:    return "LIGHT";
        case Kind::MeshPart: return "MESHPART";
        case Kind::Script:   return "SCRIPT";
        case Kind::Sound:    return "SOUND";
        case Kind::Frame:    return "FRAME";
        case Kind::TextLabel:  return "TEXTLABEL";
        case Kind::TextButton: return "TEXTBUTTON";
        case Kind::TextBox: return "TEXTBOX";
        case Kind::ImageLabel: return "IMAGELABEL";
        case Kind::Effect:   return "EFFECT";
        case Kind::Animation: return "ANIMATION";
        default:             return "?";
    }
}

static const char* kindKey(Kind k) {
    switch (k) {
        case Kind::Model:    return "model";
        case Kind::Folder:   return "folder";
        case Kind::Light:    return "light";
        case Kind::MeshPart: return "meshpart";
        case Kind::Script:   return "script";
        case Kind::Sound:    return "sound";
        case Kind::Frame:    return "frame";
        case Kind::TextLabel:  return "textlabel";
        case Kind::TextButton: return "textbutton";
        case Kind::TextBox: return "textbox";
        case Kind::ImageLabel: return "imagelabel";
        case Kind::Effect:   return "effect";
        case Kind::Animation: return "animation";
        default:             return "part";
    }
}

const char* shapeName(Shape s) {
    switch (s) {
        case Shape::Cube:     return "CUBE";
        case Shape::Sphere:   return "SPHERE";
        case Shape::Cylinder: return "CYLINDER";
        case Shape::Pyramid:  return "PYRAMID";
        case Shape::Ramp:     return "RAMP";
        case Shape::Spawn:    return "PLAYER START";
        default:              return "?";
    }
}

static const char* shapeKey(Shape s) {
    switch (s) {
        case Shape::Cube:     return "cube";
        case Shape::Sphere:   return "sphere";
        case Shape::Cylinder: return "cylinder";
        case Shape::Pyramid:  return "pyramid";
        case Shape::Ramp:     return "ramp";
        case Shape::Spawn:    return "spawn";
        default:              return "cube";
    }
}

const char* behaviorName(Behavior b) {
    switch (b) {
        case Behavior::None:    return "NONE";
        case Behavior::Rotate:  return "SPIN";
        case Behavior::Bob:     return "BOB";
        case Behavior::Collect: return "COLLECTIBLE";
        case Behavior::Lava:    return "LAVA (RESTART)";
        case Behavior::Goal:    return "GOAL (WIN)";
        default:                return "?";
    }
}

// ---------------------------------------------------------------- lighting

const char* presetName(int p) {
    switch (p) {
        case 0: return "DAY";
        case 1: return "SUNSET";
        case 2: return "NIGHT";
        case 3: return "FOG";
    }
    return "?";
}

vec3 Lighting::sunDir() const {
    float y = sunYaw * DEG, p = sunPitch * DEG;
    return normalize(vec3(std::cos(p) * std::sin(y), std::sin(p), std::cos(p) * std::cos(y)));
}

void Lighting::setSunDir(const vec3& d) {
    vec3 n = normalize(d);
    sunPitch = std::asin(clampf(n.y, -1, 1)) / DEG;
    sunYaw = std::atan2(n.x, n.z) / DEG;
}

void applyPreset(Lighting& l, int preset) {
    bool shadows = l.shadows;
    l = Lighting();
    l.shadows = shadows;
    l.preset = preset;
    switch (preset) {
        case 1: // sunset
            l.temperature = 0.35f;
            l.bloom = 0.8f;
            l.saturation = 1.12f;
            l.sunRays = 1.0f;
            l.setSunDir({-0.6f, 0.25f, -0.5f});
            l.sunColor = {1.0f, 0.62f, 0.35f};
            l.ambient = {0.34f, 0.28f, 0.36f};
            l.skyTop = {0.22f, 0.25f, 0.50f};
            l.skyHorizon = {0.98f, 0.60f, 0.38f};
            l.fogColor = {0.85f, 0.58f, 0.45f};
            l.fogDensity = 0.014f;
            break;
        case 2: // night
            l.exposure = 1.25f;
            l.bloom = 0.9f;
            l.temperature = -0.35f;
            l.vignette = 0.4f;
            l.sunRays = 0.0f;
            l.setSunDir({0.3f, 0.7f, -0.4f});
            l.sunColor = {0.10f, 0.12f, 0.20f};
            l.ambient = {0.06f, 0.07f, 0.11f};
            l.skyTop = {0.01f, 0.01f, 0.03f};
            l.skyHorizon = {0.04f, 0.05f, 0.09f};
            l.fogColor = {0.02f, 0.02f, 0.04f};
            l.fogDensity = 0.045f;
            l.sunDisc = false;
            break;
        case 3: // fog
            l.contrast = 0.95f;
            l.saturation = 0.85f;
            l.sunRays = 0.0f;
            l.shadowSoftness = 0.8f;
            l.setSunDir({0.2f, 0.9f, 0.3f});
            l.sunColor = {0.45f, 0.47f, 0.50f};
            l.ambient = {0.50f, 0.52f, 0.55f};
            l.skyTop = {0.62f, 0.64f, 0.67f};
            l.skyHorizon = {0.70f, 0.71f, 0.73f};
            l.fogColor = {0.70f, 0.71f, 0.73f};
            l.fogDensity = 0.06f;
            l.sunDisc = false;
            break;
        default: // day
            l.setSunDir({0.55f, 0.62f, -0.45f});
            break;
    }
}

static const char* MATERIALS[MATERIAL_COUNT] = {"Plastic", "Metal", "Wood", "Stone", "Concrete", "Brick",
                                                "Glass", "Fabric", "Neon", "Ice", "Grass", "Sand"};
static const float MAT_ROUGH[MATERIAL_COUNT] = {0.45f, 0.3f, 0.65f, 0.85f, 0.9f, 0.85f, 0.05f, 0.95f, 0.5f, 0.12f, 0.95f, 0.9f};
static const float MAT_METAL[MATERIAL_COUNT] = {0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

const char* materialName(int m) { return m >= 0 && m < MATERIAL_COUNT ? MATERIALS[m] : "Plastic"; }
int materialFromName(const std::string& n) {
    for (int i = 0; i < MATERIAL_COUNT; ++i) if (n == MATERIALS[i]) return i;
    return -1;
}
void applyMaterial(Entity& e, int m) {
    if (m < 0 || m >= MATERIAL_COUNT) return;
    if (m == 6 && e.material != 6 && e.transparency == 0) e.transparency = 0.7f;   // glass is see-through
    else if (m != 6 && e.material == 6 && std::fabs(e.transparency - 0.7f) < 0.001f) e.transparency = 0;
    e.material = m;
    e.roughness = MAT_ROUGH[m];
    e.metalness = MAT_METAL[m];
}

Light makeLight(const Lighting& s) {
    Light l;
    l.exposure = s.exposure;
    l.bloom = s.bloom;
    l.ao = s.ao;
    l.reflections = s.reflections;
    l.contrast = s.contrast;
    l.saturation = s.saturation;
    l.temperature = s.temperature;
    l.vignette = s.vignette;
    l.sunDir = s.sunDir();
    l.sunColor = s.sunColor * s.sunBrightness;
    l.ambient = s.ambient;
    l.skyTop = s.skyTop;
    l.skyHorizon = s.skyHorizon;
    l.fogColor = s.fogColor;
    l.fogDensity = s.fogDensity;
    l.sunDisc = s.sunDisc && s.sunPitch > -2.0f;
    l.shadows = s.shadows && s.sunPitch > 1.0f;
    l.shadowStrength = s.shadowStrength;
    l.shadowSoftness = s.shadowSoftness;
    l.sunRays = s.sunPitch > -2.0f ? s.sunRays : 0.0f;
    l.bounceLight = s.bounceLight;
    l.contactShadows = s.contactShadows;
    return l;
}

// ---------------------------------------------------------------- entities

void Entity::localBounds(vec3& mn, vec3& mx) const {
    if (kind == Kind::MeshPart) {
        const ModelAsset* m = assets::model(mesh);
        if (m->ok) { mn = m->bmin; mx = m->bmax; return; }
    }
    mn = {-0.5f, -0.5f, -0.5f};
    mx = {0.5f, 0.5f, 0.5f};
}

mat4 Entity::model() const {
    // T * Ry * Rx * Rz * S. Most scenery needs only yaw and translation.
    mat4 m = mat4::identity();
    if (rot.y != 0) m = mat4::rotateY(-rot.y * DEG);
    if (rot.x != 0) m = m * mat4::rotateX(rot.x * DEG);
    if (rot.z != 0) m = m * mat4::rotateZ(rot.z * DEG);
    for (int i = 0; i < 3; ++i) {
        m.m[i] *= scale.x;
        m.m[4+i] *= scale.y;
        m.m[8+i] *= scale.z;
    }
    m.m[12] = pos.x; m.m[13] = pos.y; m.m[14] = pos.z;
    return m;
}

vec3 Entity::spotDirection() const {
    mat4 r = mat4::rotateY(-rot.y * DEG) * mat4::rotateX(rot.x * DEG) * mat4::rotateZ(rot.z * DEG);
    vec3 d{-r.m[4], -r.m[5], -r.m[6]};   // the rotated -Y axis
    return normalize(d);
}

AABB Entity::bounds() const {
    vec3 lmin, lmax;
    localBounds(lmin, lmax);
    if (rot.x == 0 && rot.y == 0 && rot.z == 0) return {pos + lmin * scale, pos + lmax * scale};
    mat4 m = model();
    if (kind != Kind::MeshPart) {
        // Unit primitives are centred. Project their three half axes onto each world axis.
        auto half = [&](int i) {
            return 0.5f * (std::fabs(m.m[i]) + std::fabs(m.m[4+i]) + std::fabs(m.m[8+i]));
        };
        vec3 h{half(0), half(1), half(2)};
        return {pos - h, pos + h};
    }
    AABB b{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
    for (int i = 0; i < 8; ++i) {
        vec3 c{(i & 1) ? lmax.x : lmin.x, (i & 2) ? lmax.y : lmin.y, (i & 4) ? lmax.z : lmin.z};
        vec3 p = m.transformPoint(c);
        b.min = {std::fmin(b.min.x, p.x), std::fmin(b.min.y, p.y), std::fmin(b.min.z, p.z)};
        b.max = {std::fmax(b.max.x, p.x), std::fmax(b.max.y, p.y), std::fmax(b.max.z, p.z)};
    }
    return b;
}

// ---------------------------------------------------------------- object management

std::string Scene::uniqueName(const std::string& base) const {
    for (int n = 1;; ++n) {
        std::string name = base + " " + std::to_string(n);
        bool used = false;
        for (const Entity& e : entities)
            if (e.name == name) { used = true; break; }
        if (!used) return name;
    }
}

const char* effectPresetName(int p) {
    static const char* n[EFFECT_PRESETS] = {"SPARKLE", "FIRE", "SMOKE", "SPARKS", "MAGIC", "SNOW", "RAIN", "EXPLOSION", "FOUNTAIN", "DUST"};
    return p >= 0 && p < EFFECT_PRESETS ? n[p] : "?";
}

void applyEffectPreset(Entity& e, int p) {
    // everything back to a neutral start, then the preset's values
    e.rate = 20; e.burst = 0; e.lifeMin = 1; e.lifeMax = 1.5f; e.speedMin = 1; e.speedMax = 2; e.spread = 25;
    e.dir = {0, 1, 0}; e.fxGravity = 0; e.drag = 0; e.sizeStart = 0.3f; e.sizeEnd = 0.1f; e.alphaStart = 1; e.alphaEnd = 0;
    e.look = 0; e.glow = true; e.area = {}; e.limit = 500;
    switch (p) {
        case 0:  // sparkle: little stars around
            e.color = {1, 0.95f, 0.6f}; e.colorEnd = {1, 0.7f, 0.3f}; e.rate = 15; e.spread = 180; e.speedMin = 0.2f; e.speedMax = 0.6f;
            e.sizeStart = 0.18f; e.sizeEnd = 0; e.area = {1, 1, 1};
            break;
        case 1:  // fire
            e.color = {1, 0.75f, 0.2f}; e.colorEnd = {0.9f, 0.15f, 0.05f}; e.rate = 60; e.lifeMin = 0.5f; e.lifeMax = 1.0f;
            e.speedMin = 1.2f; e.speedMax = 2.2f; e.spread = 15; e.fxGravity = -0.15f; e.sizeStart = 0.6f; e.sizeEnd = 0.1f;
            e.alphaStart = 0.55f; e.area = {0.5f, 0, 0.5f};
            break;
        case 2:  // smoke
            e.color = {0.3f, 0.3f, 0.32f}; e.colorEnd = {0.55f, 0.55f, 0.58f}; e.rate = 12; e.lifeMin = 2.5f; e.lifeMax = 4;
            e.speedMin = 0.6f; e.speedMax = 1.1f; e.spread = 20; e.drag = 0.4f; e.sizeStart = 0.5f; e.sizeEnd = 2.2f;
            e.alphaStart = 0.35f; e.glow = false; e.area = {0.4f, 0, 0.4f};
            break;
        case 3:  // sparks
            e.color = {1, 0.9f, 0.5f}; e.colorEnd = {1, 0.4f, 0.1f}; e.rate = 40; e.lifeMin = 0.4f; e.lifeMax = 0.9f;
            e.speedMin = 4; e.speedMax = 8; e.spread = 50; e.fxGravity = 1; e.sizeStart = 0.12f; e.sizeEnd = 0.05f; e.look = 2;
            break;
        case 4:  // magic
            e.color = {0.6f, 0.4f, 1}; e.colorEnd = {0.2f, 0.9f, 1}; e.rate = 35; e.lifeMin = 1; e.lifeMax = 2;
            e.speedMin = 0.3f; e.speedMax = 1; e.spread = 180; e.fxGravity = -0.1f; e.sizeStart = 0.25f; e.sizeEnd = 0;
            e.area = {1.2f, 0.2f, 1.2f};
            break;
        case 5:  // snow
            e.color = {1, 1, 1}; e.colorEnd = {0.9f, 0.95f, 1}; e.rate = 80; e.lifeMin = 5; e.lifeMax = 7; e.dir = {0, -1, 0};
            e.speedMin = 0.8f; e.speedMax = 1.4f; e.spread = 10; e.sizeStart = 0.12f; e.sizeEnd = 0.12f; e.alphaStart = 0.9f;
            e.alphaEnd = 0.6f; e.glow = false; e.area = {30, 0, 30}; e.limit = 1500;
            break;
        case 6:  // rain
            e.color = {0.7f, 0.8f, 1}; e.colorEnd = {0.7f, 0.8f, 1}; e.rate = 400; e.lifeMin = 1.2f; e.lifeMax = 1.4f; e.dir = {0, -1, 0};
            e.speedMin = 14; e.speedMax = 16; e.spread = 2; e.sizeStart = 0.05f; e.sizeEnd = 0.05f; e.alphaStart = 0.6f;
            e.alphaEnd = 0.5f; e.look = 2; e.glow = false; e.area = {30, 0, 30}; e.limit = 3000;
            break;
        case 7:  // explosion: one big burst
            e.color = {1, 0.85f, 0.3f}; e.colorEnd = {0.5f, 0.1f, 0.05f}; e.rate = 0; e.burst = 80; e.lifeMin = 0.5f; e.lifeMax = 1.2f;
            e.speedMin = 3; e.speedMax = 9; e.spread = 180; e.drag = 2; e.sizeStart = 0.8f; e.sizeEnd = 0.2f;
            break;
        case 8:  // fountain
            e.color = {0.5f, 0.75f, 1}; e.colorEnd = {0.8f, 0.9f, 1}; e.rate = 120; e.lifeMin = 1.2f; e.lifeMax = 1.6f;
            e.speedMin = 6; e.speedMax = 7; e.spread = 8; e.fxGravity = 1; e.sizeStart = 0.15f; e.sizeEnd = 0.1f; e.alphaStart = 0.8f;
            e.glow = false;
            break;
        case 9:  // dust
            e.color = {0.75f, 0.65f, 0.5f}; e.colorEnd = {0.8f, 0.72f, 0.6f}; e.rate = 10; e.lifeMin = 3; e.lifeMax = 5;
            e.speedMin = 0.05f; e.speedMax = 0.2f; e.spread = 180; e.sizeStart = 0.06f; e.sizeEnd = 0.06f; e.alphaStart = 0.6f;
            e.alphaEnd = 0; e.glow = false; e.area = {6, 2, 6};
            break;
        default: break;
    }
}

Entity& Scene::add(Kind kind, Shape shape, int parent, bool autoName) {
    Entity e;
    e.id = nextId++;
    e.kind = kind;
    e.shape = shape;
    e.parent = parent;
    std::string base;
    switch (kind) {
        case Kind::Part:
            switch (shape) {
                case Shape::Cube:     e.color = {0.80f, 0.80f, 0.82f}; break;
                case Shape::Sphere:   e.color = {0.90f, 0.45f, 0.35f}; break;
                case Shape::Cylinder: e.color = {0.45f, 0.65f, 0.90f}; break;
                case Shape::Pyramid:  e.color = {0.95f, 0.80f, 0.30f}; break;
                case Shape::Ramp:     e.color = {0.70f, 0.55f, 0.40f}; break;
                case Shape::Spawn:
                    e.color = {0.30f, 0.90f, 0.40f};
                    e.scale = {0.7f, 1.8f, 0.7f};
                    e.solid = false;
                    e.castShadow = false;
                    break;
                default: break;
            }
            base = shapeName(shape);
            break;
        case Kind::Model:  base = "MODEL"; break;
        case Kind::Folder: base = "FOLDER"; break;
        case Kind::Light:
            base = "LIGHT";
            e.color = {1.0f, 0.85f, 0.6f};
            e.scale = {0.4f, 0.4f, 0.4f};
            e.solid = false;
            e.castShadow = false;
            break;
        case Kind::MeshPart:
            base = "MESH";
            e.color = {1, 1, 1};
            break;
        case Kind::Script:
            base = "SCRIPT";
            e.solid = false;
            e.castShadow = false;
            e.source = "-- " + std::string("New script\n") + "print(\"Hello from \" .. script.Name)\n";
            break;
        case Kind::Sound:
            base = "SOUND";
            e.range = 30;
            break;
        case Kind::Frame:
            base = "FRAME";
            e.color = {0.12f, 0.13f, 0.16f};
            e.bgAlpha = 0.8f;
            e.gpos = {0, 20, 0, 20};
            e.gsize = {0, 240, 0, 140};
            break;
        case Kind::TextLabel:
            base = "TEXTLABEL";
            e.text = "Label";
            e.color = {0.12f, 0.13f, 0.16f};
            e.bgAlpha = 0;
            e.gpos = {0, 20, 0, 20};
            e.gsize = {0, 200, 0, 40};
            e.textSize = 3;
            break;
        case Kind::TextButton:
            base = "TEXTBUTTON";
            e.text = "Button";
            e.color = {0.26f, 0.56f, 0.96f};
            e.gpos = {0, 20, 0, 20};
            e.gsize = {0, 180, 0, 44};
            e.textSize = 3;
            break;
        case Kind::TextBox:
            base = "TEXTBOX";
            e.text = "";
            e.placeholder = "Type here...";
            e.color = {0.95f, 0.95f, 0.97f};
            e.textColor = {0.08f, 0.09f, 0.12f};
            e.border = 2;
            e.borderColor = {0.26f, 0.56f, 0.96f};
            e.gpos = {0, 20, 0, 20};
            e.gsize = {0, 220, 0, 40};
            e.textSize = 2;
            e.align = 0;
            break;
        case Kind::Effect:
            base = "EFFECT";
            e.scale = {0.4f, 0.4f, 0.4f};
            applyEffectPreset(e, 0);
            break;
        case Kind::Animation:
            base = "ANIMATION";
            break;
        case Kind::ImageLabel:
            base = "IMAGELABEL";
            e.color = {1, 1, 1};
            e.gpos = {0, 20, 0, 20};
            e.gsize = {0, 120, 0, 120};
            break;
        default: break;
    }
    if (kind == Kind::Sound || kind == Kind::Effect || kind == Kind::Animation || e.isGui()) {
        e.solid = false;
        e.castShadow = false;
    }
    // "CUBE" -> "Cube"
    for (size_t i = 1; i < base.size(); ++i) base[i] = (char)std::tolower((unsigned char)base[i]);
    if (autoName) e.name = uniqueName(base);
    int root = rootService(e.parent);
    e.live = root == WORKSPACE || root == GUI_SERVICE;
    entities.push_back(e);
    return entities.back();
}

int Scene::duplicate(int id, int parent) {
    const Entity* src = find(id);
    if (!src) return 0;
    Entity e = *src;
    e.voice = 0;  // a copy isn't playing
    e.id = nextId++;
    e.parent = parent;
    std::string base = src->name;
    size_t sp = base.find_last_of(' ');
    if (sp != std::string::npos && sp + 1 < base.size() &&
        base.find_first_not_of("0123456789", sp + 1) == std::string::npos)
        base = base.substr(0, sp);
    if (src->kind == Kind::Part && src->shape == Shape::Spawn) return 0;  // only one player start
    e.name = parent == src->parent ? uniqueName(base) : src->name;
    int newId = e.id;
    std::vector<int> kids = children(id);
    entities.push_back(e);
    int root = rootService(parent);
    entities.back().live = root == WORKSPACE || root == GUI_SERVICE;
    for (int k : kids) duplicate(k, newId);
    return newId;
}

void Scene::rebuildIndex() const {
    int maxId = 0;
    for (const Entity& e : entities) maxId = std::max(maxId, e.id);
    idx_.assign((size_t)maxId + 1, -1);
    for (size_t i = 0; i < entities.size(); ++i)
        if (entities[i].id >= 0) idx_[(size_t)entities[i].id] = (int)i;
    idxSize_ = entities.size();
}

int Scene::indexOf(int id) const {
    if (id < 0) return -1;
    if (idxSize_ != (size_t)-1 && idxSize_ < entities.size()) {
        // objects were added at the end: add them to the table
        for (size_t i = idxSize_; i < entities.size(); ++i) {
            int eid = entities[i].id;
            if (eid < 0) continue;
            if ((size_t)eid >= idx_.size()) idx_.resize((size_t)eid + 1, -1);
            idx_[(size_t)eid] = (int)i;
        }
        idxSize_ = entities.size();
    }
    for (int pass = 0; pass < 2; ++pass) {
        if (idxSize_ != entities.size()) rebuildIndex();
        if ((size_t)id < idx_.size()) {
            int i = idx_[(size_t)id];
            if (i >= 0 && (size_t)i < entities.size() && entities[(size_t)i].id == id) return i;
            if (i < 0) return -1;
        } else return -1;
        idxSize_ = (size_t)-1;   // the list was reordered: build the table again
    }
    return -1;
}

Entity* Scene::find(int id) {
    int i = indexOf(id);
    return i >= 0 ? &entities[i] : nullptr;
}

const Entity* Scene::find(int id) const {
    int i = indexOf(id);
    return i >= 0 ? &entities[i] : nullptr;
}

void Scene::removeTree(int id) {
    std::vector<int> ids{id};
    descendants(id, ids);
    // Compact once even when deleting a model with many children.
    if (ids.size() == 1) {
        int i = indexOf(id);
        if (i < 0) return;
        entities.erase(entities.begin() + i);
    } else {
        std::vector<bool> removed(entities.size());
        for (int d : ids) {
            int i = indexOf(d);
            if (i >= 0) removed[i] = true;
        }
        size_t dst = 0;
        for (size_t i = 0; i < entities.size(); ++i) {
            if (removed[i]) continue;
            if (dst != i) entities[dst] = std::move(entities[i]);
            ++dst;
        }
        entities.resize(dst);
    }
    invalidateIndex();
}

void Scene::clear() {
    entities.clear();
    invalidateIndex();
    lighting = Lighting();
    applyPreset(lighting, 0);
    gravity = 20.0f;
    drawDistance = 1000.0f;
    nextId = 1;
}

// Appending objects extends the index. Erases and reordering invalidate it.
void Scene::indexChildren() const {
    if (childCount_ > entities.size()) { children_.clear(); childCount_ = 0; }
    while (childCount_ < entities.size()) {
        const auto& e = entities[childCount_++];
        children_[e.parent].push_back(e.id);
    }
}

const std::vector<int>& Scene::childIds(int parent) const {
    if (childCount_ != entities.size()) indexChildren();
    static const std::vector<int> empty;
    auto it = children_.find(parent);
    return it == children_.end() ? empty : it->second;
}

void Scene::descendants(int id, std::vector<int>& out) const {
    for (int child : childIds(id)) {
        out.push_back(child);
        descendants(child, out);
    }
}

bool Scene::isAncestor(int ancestor, int id) const {
    const Entity* e = find(id);
    int guard = 0;
    while (e && guard++ < 10000) {
        if (e->parent == ancestor) return true;
        if (isService(e->parent)) return false;
        e = find(e->parent);
    }
    return false;
}

bool Scene::canParent(int id, int newParent) const {
    if (id == newParent || isService(id)) return false;
    if (newParent == NO_PARENT) return find(id) != nullptr;
    if (newParent == LIGHTING) return false;              // Lighting only holds settings
    if (const Entity* e = find(id)) {
        // GUI elements live in GUI (or in other GUI elements, or in storage); only they go there
        const Entity* np = isService(newParent) ? nullptr : find(newParent);
        bool guiTarget = newParent == GUI_SERVICE || (np && np->isGui());
        if (guiTarget && !(e->isGui() || e->kind == Kind::Script || e->kind == Kind::Sound)) return false;
        if (e->isGui() && !(guiTarget || newParent == GAMESTORAGE || (np && np->kind == Kind::Folder && rootService(newParent) != WORKSPACE)))
            return false;
        if (np && (np->kind == Kind::Script || np->kind == Kind::Sound || np->kind == Kind::Effect || np->kind == Kind::Animation)) return false;  // they hold nothing
    }
    if (!isService(newParent) && !find(newParent)) return false;
    if (!isService(newParent) && isAncestor(id, newParent)) return false;  // can't go inside itself
    return find(id) != nullptr;
}

bool Scene::setParent(int id, int newParent) {
    if (!canParent(id, newParent)) return false;
    int i = indexOf(id);
    // Scripts usually parent a freshly appended leaf. It is already last.
    if ((size_t)i + 1 == entities.size() && childIds(id).empty()) {
        Entity& leaf = entities.back();
        children_.at(leaf.parent).pop_back();
        children_[newParent].push_back(id);
        leaf.parent = newParent;
        int root = rootService(newParent);
        leaf.live = root == WORKSPACE || root == GUI_SERVICE;
        return true;
    }
    Entity e = entities[i];
    e.parent = newParent;
    entities.erase(entities.begin() + i);
    entities.push_back(e);
    invalidateIndex();
    refresh();
    return true;
}

int Scene::rootService(int id) const {
    if (isService(id)) return id;
    const Entity* e = find(id);
    int guard = 0;
    while (e && guard++ < 10000) {
        if (isService(e->parent)) return e->parent;
        if (e->parent == NO_PARENT) return NO_PARENT;
        e = find(e->parent);
    }
    return NO_PARENT;
}

void Scene::refresh() {
    // each object's top service, remembered along the way (parents are looked up once)
    if (idxSize_ != entities.size()) rebuildIndex();
    const int UNKNOWN = 1;   // services and NO_PARENT are <= 0
    std::vector<int> root(entities.size(), UNKNOWN);
    std::vector<int> chain;
    for (size_t i = 0; i < entities.size(); ++i) {
        if (root[i] != UNKNOWN) continue;
        chain.clear();
        int cur = (int)i, r = NO_PARENT;
        int guard = 0;
        while (guard++ < 10000) {
            if (root[(size_t)cur] != UNKNOWN) { r = root[(size_t)cur]; break; }
            chain.push_back(cur);
            int p = entities[(size_t)cur].parent;
            if (isService(p)) { r = p; break; }
            if (p == NO_PARENT) { r = NO_PARENT; break; }
            int pi = indexOf(p);
            if (pi < 0) { r = NO_PARENT; break; }
            cur = pi;
        }
        for (int c : chain) root[(size_t)c] = r;
    }
    for (size_t i = 0; i < entities.size(); ++i)
        entities[i].live = root[i] == WORKSPACE || root[i] == GUI_SERVICE;
}

void Scene::makeBaseplate() {
    clear();
    Entity& g = add(Kind::Part, Shape::Cube);
    g.name = "Baseplate";
    g.pos = {0, -0.5f, 0};
    g.scale = {64, 1, 64};
    g.color = {0.46f, 0.50f, 0.46f};
    g.checker = 0.5f;
    Entity& s = add(Kind::Part, Shape::Spawn);
    s.name = "Player start";
    s.pos = {0, 0.9f, 0};
    refresh();
}

void Scene::makeMultiplayer() {
    clear();
    Entity& g = add(Kind::Part, Shape::Cube);
    g.name = "Arena";
    g.pos = {0, -0.5f, 0};
    g.scale = {48, 1, 48};
    g.color = {0.36f, 0.42f, 0.55f};
    g.checker = 0.5f;
    Entity& s = add(Kind::Part, Shape::Spawn);
    s.name = "Player start";
    s.pos = {0, 0.9f, 10};
    // platforms around the middle, a ramp and a lift
    const vec3 cols[4] = {{0.95f, 0.45f, 0.25f}, {0.35f, 0.75f, 0.40f}, {0.26f, 0.56f, 0.96f}, {0.85f, 0.35f, 0.80f}};
    for (int i = 0; i < 4; ++i) {
        float a = i * 1.5707963f;
        Entity& p = add(Kind::Part, Shape::Cube);
        p.name = "Platform " + std::to_string(i + 1);
        p.pos = {std::sin(a) * 12, 0.5f + i * 0.75f, -std::cos(a) * 12};
        p.scale = {5, 1 + i * 1.5f, 5};
        p.color = cols[i];
    }
    Entity& r = add(Kind::Part, Shape::Ramp);
    r.name = "Ramp";
    r.pos = {-6, 0.75f, 4};
    r.scale = {3, 1.5f, 5};
    r.color = {0.75f, 0.72f, 0.66f};
    Entity& lift = add(Kind::Part, Shape::Cube);
    lift.name = "Lift";
    lift.pos = {0, 0.25f, 0};
    lift.scale = {4, 0.5f, 4};
    lift.color = {0.97f, 0.80f, 0.25f};
    lift.glow = true;
    int liftId = lift.id;
    Entity& an = add(Kind::Animation, Shape::Cube, liftId);
    an.name = "Up and down";
    an.length = 6;
    an.looped = true;
    an.autoplay = true;
    AnimTrack tr;
    AnimKey k0, k1, k2, k3;
    k1.t = 2; k1.dpos = {0, 5, 0};
    k2.t = 4; k2.dpos = {0, 5, 0};
    k3.t = 6;
    tr.keys = {k0, k1, k2, k3};
    an.tracks.push_back(tr);
    // gems
    int gems = add(Kind::Folder).id;
    find(gems)->name = "Gems";
    const vec3 gp[6] = {{12, 2.6f, 0}, {0, 4.1f, 12}, {-12, 5.6f, 0}, {0, 1.6f, -12}, {0, 6.4f, 0}, {-6, 2.3f, 6}};
    for (int i = 0; i < 6; ++i) {
        Entity& k = add(Kind::Part, Shape::Pyramid, gems);
        k.name = "Gem " + std::to_string(i + 1);
        k.pos = gp[i];
        k.scale = {0.6f, 0.6f, 0.6f};
        k.color = {0.25f, 0.95f, 1.0f};
        k.glow = true;
        k.solid = false;
        k.castShadow = false;
        k.behavior = Behavior::Rotate;
    }
    Entity& board = add(Kind::TextLabel, Shape::Cube, GUI_SERVICE);
    board.name = "Scoreboard";
    board.text = "";
    board.gpos = {0.5f, 0, 0, 40};
    board.anchor = {0.5f, 0, 0};
    board.gsize = {0, 520, 0, 34};
    board.color = {0.05f, 0.06f, 0.10f};
    board.bgAlpha = 0.55f;
    board.textSize = 2;
    Entity& sc = add(Kind::Script);
    sc.name = "Multiplayer";
    sc.source =
        "-- MULTIPLAYER TEST\n"
        "-- Host:    TEST menu (the arrow next to TEST) > HOST GAME, then tell your friends the code.\n"
        "-- Friends: TEST menu > JOIN GAME, type the code (or pick the game from the list).\n"
        "-- The gems are shared: whoever touches one first gets the point, on every screen.\n"
        "\n"
        "local scores = {}\n"
        "local taken = []\n"
        "local board = gui.Scoreboard\n"
        "local gems = workspace.Gems\n"
        "\n"
        "local function show()\n"
        "    local text = \"\"\n"
        "    for name in Multiplayer.Players do\n"
        "        text = text .. name .. \": \" .. (scores[name] or 0) .. \"   \"\n"
        "    end\n"
        "    board.Text = text\n"
        "end\n"
        "\n"
        "local function take(gemName, who)\n"
        "    local gem = gems:FindFirstChild(gemName)\n"
        "    if gem then\n"
        "        gem:Destroy()\n"
        "        taken:push(gemName)\n"
        "        scores[who] = (scores[who] or 0) + 1\n"
        "        show()\n"
        "    end\n"
        "end\n"
        "\n"
        "for gem in gems:GetChildren() do\n"
        "    local gemName = gem.Name\n"
        "    gem.Touched:Connect(function()\n"
        "        take(gemName, Multiplayer.MyName)\n"
        "        Multiplayer:Send(\"take\", gemName)\n"
        "    end)\n"
        "end\n"
        "\n"
        "Multiplayer.Received:Connect(function(what, value, from)\n"
        "    if what == \"take\" then\n"
        "        take(value, from)\n"
        "    elseif what == \"state\" then\n"
        "        -- the host tells a new player what already happened\n"
        "        for gemName in value.taken do\n"
        "            local gem = gems:FindFirstChild(gemName)\n"
        "            if gem then gem:Destroy() end\n"
        "        end\n"
        "        scores = value.scores\n"
        "        show()\n"
        "    end\n"
        "end)\n"
        "\n"
        "Multiplayer.PlayerJoined:Connect(function(name)\n"
        "    message(name .. \" joined!\", 2)\n"
        "    if Multiplayer.IsHost then\n"
        "        Multiplayer:Send(\"state\", {taken = taken, scores = scores})\n"
        "    end\n"
        "    show()\n"
        "end)\n"
        "\n"
        "Multiplayer.PlayerLeft:Connect(function(name)\n"
        "    message(name .. \" left\", 2)\n"
        "    show()\n"
        "end)\n"
        "\n"
        "if Multiplayer.Active then\n"
        "    message(\"You are \" .. Multiplayer.MyName .. \" - \" .. Multiplayer.Count .. \" playing\", 3)\n"
        "else\n"
        "    message(\"Alone for now: TEST menu > HOST GAME lets friends join\", 4)\n"
        "end\n"
        "show()\n"
        ;
    refresh();
}

void Scene::makeDefault() {
    clear();
    Entity& g = add(Kind::Part, Shape::Cube);
    g.name = "Ground";
    g.pos = {0, -0.5f, 0};
    g.scale = {40, 1, 40};
    g.color = {0.50f, 0.62f, 0.44f};
    applyMaterial(g, 10);
    g.checker = 0.5f;

    Entity& s = add(Kind::Part, Shape::Spawn);
    s.pos = {0, 0.9f, 8};

    int crates = add(Kind::Model).id;
    find(crates)->name = "Crates";
    Entity& b1 = add(Kind::Part, Shape::Cube, crates);
    b1.name = "Crate 1";
    b1.pos = {-3, 0.5f, 0};
    b1.color = {0.75f, 0.52f, 0.32f};
    applyMaterial(b1, 2);
    Entity& b2 = add(Kind::Part, Shape::Cube, crates);
    b2.name = "Crate 2";
    b2.pos = {-1.5f, 1.0f, -3};
    b2.scale = {2, 2, 2};
    b2.color = {0.75f, 0.52f, 0.32f};
    applyMaterial(b2, 2);

    Entity& r = add(Kind::Part, Shape::Ramp);
    r.pos = {4, 1, -1};
    r.scale = {3, 2, 5};

    Entity& p = add(Kind::Part, Shape::Cube);
    p.name = "Platform";
    p.pos = {4, 1.75f, -6};
    p.scale = {5, 0.5f, 5};
    p.color = {0.55f, 0.58f, 0.66f};
    applyMaterial(p, 4);
    p.checker = 1;

    int crystals = add(Kind::Folder).id;
    find(crystals)->name = "Crystals";
    Entity& k = add(Kind::Part, Shape::Pyramid, crystals);
    k.name = "Crystal";
    k.pos = {4, 3.0f, -6};
    k.scale = {0.5f, 0.5f, 0.5f};
    k.color = {0.25f, 0.95f, 1.0f};
    k.glow = true;
    k.solid = false;
    k.castShadow = false;
    k.behavior = Behavior::Collect;
    Entity k2 = k;
    k2.id = nextId++;
    k2.pos = {-1.5f, 2.6f, -3};
    entities.push_back(k2);

    Entity& sp = add(Kind::Part, Shape::Sphere);
    sp.pos = {0, 1.5f, -8};
    sp.scale = {2, 2, 2};
    sp.behavior = Behavior::Bob;
    applyMaterial(sp, 1);
    sp.roughness = 0.18f;

    Entity& lamp = add(Kind::Light);
    lamp.name = "Lamp";
    lamp.pos = {4, 3.6f, -4};

    Entity& spare = add(Kind::Part, Shape::Cube, GAMESTORAGE);
    spare.name = "Spare Crate";
    spare.color = {0.75f, 0.52f, 0.32f};
    applyMaterial(spare, 2);
    spare.pos = {0, 0.5f, 0};
    spare.frozen = false;   // it falls when a script brings it into the world

    Entity& sc = add(Kind::Script);
    sc.name = "Welcome";
    sc.source =
        "-- This script runs when you press Play (F5).\n"
        "-- Double-click a script in the Explorer to edit it.\n"
        "\n"
        "print(\"Welcome to SLC Engine!\")\n"
        "message(\"Collect the crystals!\", 3)\n"
        "\n"
        "-- the sphere changes color every second\n"
        "local sphere = workspace:FindFirstChild(\"Sphere 1\")\n"
        "every(1, function()\n"
        "    if sphere then\n"
        "        sphere.Color = Color(math.random(), math.random(), math.random())\n"
        "    end\n"
        "end)\n"
        "\n"
        "-- stepping on the platform brings a crate out of GameStorage\n"
        "local platform = workspace.Platform\n"
        "local spare = game.GameStorage:FindFirstChild(\"Spare Crate\")\n"
        "local spawned = false\n"
        "\n"
        "platform.Touched:Connect(function(player)\n"
        "    if spawned then return end\n"
        "    spawned = true\n"
        "    local crate = spare:Clone()\n"
        "    crate.Position = platform.Position + Vector(1.5, 0.75, 0)\n"
        "    crate.Parent = workspace\n"
        "    message(\"A crate appeared!\", 2)\n"
        "end)\n";
    refresh();
}

// ---------------------------------------------------------------- saving

static void putVec(std::ostringstream& o, const char* key, const vec3& v) {
    char buf[200];
    std::snprintf(buf, sizeof(buf), "%s %g %g %g\n", key, v.x, v.y, v.z);
    o << buf;
}

std::string Scene::serialize() const {
    std::ostringstream o;
    o << "SLC_SCENE 3\n";
    o << "workspace gravity " << gravity << "\n";
    if (drawDistance != 1000.0f) o << "workspace drawdistance " << drawDistance << "\n";
    const Lighting& l = lighting;
    o << "lighting preset " << l.preset << "\n";
    o << "lighting sun " << l.sunYaw << " " << l.sunPitch << " " << l.sunBrightness << "\n";
    putVec(o, "lighting sunColor", l.sunColor);
    putVec(o, "lighting ambient", l.ambient);
    putVec(o, "lighting skyTop", l.skyTop);
    putVec(o, "lighting skyHorizon", l.skyHorizon);
    putVec(o, "lighting fogColor", l.fogColor);
    o << "lighting fogDensity " << l.fogDensity << "\n";
    o << "lighting shadows " << (l.shadows ? 1 : 0) << " " << l.shadowStrength << " " << l.shadowSoftness << "\n";
    o << "lighting sunDisc " << (l.sunDisc ? 1 : 0) << "\n";
    o << "lighting picture " << l.exposure << " " << l.bloom << " " << l.ao << " " << (l.reflections ? 1 : 0) << " " << l.contrast
      << " " << l.saturation << " " << l.temperature << " " << l.vignette << "\n";
    o << "lighting rays " << l.sunRays << " " << l.bounceLight << " " << l.contactShadows << "\n";
    for (const Entity& e : entities) {
        o << "entity\n";
        o << "id " << e.id << "\n";
        o << "class " << kindKey(e.kind) << "\n";
        o << "parent " << e.parent << "\n";
        o << "name " << e.name << "\n";
        if (e.isGroup()) {
            if (e.kind == Kind::Model && (e.rot.x != 0 || e.rot.y != 0 || e.rot.z != 0)) putVec(o, "rot", e.rot);
            if (!e.frozen) o << "frozen 0\n";
            if (e.vehicle) {
                const Entity::VehicleCfg& v = e.veh;
                o << "vehicle " << v.mass << " " << v.driveForce << " " << v.topSpeed << " " << v.gears << " " << v.driveBias << " "
                  << v.brakeForce << " " << v.brakeBias << " " << v.handbrake << " " << v.steerLock << " " << v.gripMax << " "
                  << v.gripMin << " " << v.slipAngle << " " << v.stiffness << " " << v.damping << " " << v.travel << " "
                  << v.antiRoll << " " << v.downforce << " " << v.rollCentre << " " << v.comOffset.x << " " << v.comOffset.y << " "
                  << v.comOffset.z << " " << v.mode << "\n";
            }
            o << "end\n";
            continue;
        }
        if (e.kind == Kind::Effect) {
            putVec(o, "pos", e.pos);
            putVec(o, "color", e.color);
            putVec(o, "colorend", e.colorEnd);
            o << "visible " << (e.visible ? 1 : 0) << "\n";
            o << "rate " << e.rate << "\n";
            o << "burst " << e.burst << "\n";
            o << "life " << e.lifeMin << " " << e.lifeMax << "\n";
            o << "speed " << e.speedMin << " " << e.speedMax << "\n";
            o << "spread " << e.spread << "\n";
            putVec(o, "dir", e.dir);
            o << "fxgravity " << e.fxGravity << "\n";
            o << "drag " << e.drag << "\n";
            o << "size " << e.sizeStart << " " << e.sizeEnd << "\n";
            o << "alpha " << e.alphaStart << " " << e.alphaEnd << "\n";
            o << "look " << e.look << "\n";
            o << "glow " << (e.glow ? 1 : 0) << "\n";
            putVec(o, "area", e.area);
            o << "limit " << e.limit << "\n";
            o << "end\n";
            continue;
        }
        if (e.kind == Kind::Animation) {
            o << "length " << e.length << "\n";
            o << "animspeed " << e.animSpeed << "\n";
            o << "looped " << (e.looped ? 1 : 0) << "\n";
            o << "autoplay " << (e.autoplay ? 1 : 0) << "\n";
            for (const AnimTrack& tr : e.tracks) {
                o << "track " << tr.target << "\n";
                for (const AnimKey& k : tr.keys)
                    o << "key " << k.t << " " << k.dpos.x << " " << k.dpos.y << " " << k.dpos.z << " " << k.q[0] << " " << k.q[1]
                      << " " << k.q[2] << " " << k.q[3] << " " << k.dscale.x << " " << k.dscale.y << " " << k.dscale.z << " " << k.ease << "\n";
            }
            o << "end\n";
            continue;
        }
        if (e.kind == Kind::Sound) {
            if (!e.audio.empty()) o << "audio " << e.audio << "\n";
            o << "volume " << e.volume << "\n";
            o << "pitch " << e.pitch << "\n";
            o << "looped " << (e.looped ? 1 : 0) << "\n";
            o << "autoplay " << (e.autoplay ? 1 : 0) << "\n";
            o << "range " << e.range << "\n";
            o << "end\n";
            continue;
        }
        if (e.isGui()) {
            o << "gpos " << e.gpos.sx << " " << e.gpos.ox << " " << e.gpos.sy << " " << e.gpos.oy << "\n";
            o << "gsize " << e.gsize.sx << " " << e.gsize.ox << " " << e.gsize.sy << " " << e.gsize.oy << "\n";
            o << "anchor " << e.anchor.x << " " << e.anchor.y << "\n";
            putVec(o, "color", e.color);
            o << "bgalpha " << e.bgAlpha << "\n";
            o << "visible " << (e.visible ? 1 : 0) << "\n";
            if (e.border > 0) { o << "border " << e.border << "\n"; putVec(o, "bordercolor", e.borderColor); }
            if (e.hasText()) {
                o << "text " << e.text << "\n";
                putVec(o, "textcolor", e.textColor);
                if (e.textTransparency > 0) o << "texttransparency " << e.textTransparency << "\n";
                o << "textsize " << e.textSize << "\n";
                o << "align " << e.align << "\n";
                if (e.font) o << "font " << e.font << "\n";
            }
            if (e.kind == Kind::TextBox) {
                if (!e.placeholder.empty()) o << "placeholder " << e.placeholder << "\n";
                if (e.numbersOnly) o << "numbersonly 1\n";
            }
            if (e.zindex) o << "zindex " << e.zindex << "\n";
            if (e.grot != 0) o << "grot " << e.grot << "\n";
            if (e.clipChildren) o << "clipchildren 1\n";
            if (e.scrollable) o << "scrollable 1\n";
            if (e.mousePass) o << "mousepass 1\n";
            if (e.kind == Kind::ImageLabel && !e.texture.empty()) o << "texture " << e.texture << "\n";
            o << "end\n";
            continue;
        }
        if (e.kind == Kind::Script) {
            o << "visible " << (e.visible ? 1 : 0) << "\n";
            if (e.module) o << "module 1\n";
            // the code, one "line" entry per line of source
            size_t st = 0;
            while (st <= e.source.size()) {
                size_t nl = e.source.find('\n', st);
                std::string ln = e.source.substr(st, nl == std::string::npos ? std::string::npos : nl - st);
                if (nl == std::string::npos && ln.empty()) break;
                if (!ln.empty() && ln.back() == '\r') ln.pop_back();
                o << "line " << ln << "\n";
                if (nl == std::string::npos) break;
                st = nl + 1;
            }
            o << "end\n";
            continue;
        }
        putVec(o, "pos", e.pos);
        if (e.kind != Kind::Light) {
            putVec(o, "rot", e.rot);
            putVec(o, "scale", e.scale);
        }
        putVec(o, "color", e.color);
        o << "visible " << (e.visible ? 1 : 0) << "\n";
        if (e.kind == Kind::Light) {
            o << "brightness " << e.brightness << "\n";
            o << "range " << e.range << "\n";
            if (e.spot) {
                o << "spot " << e.spotAngle << "\n";
                putVec(o, "rot", e.rot);
            }
            if (!e.lightShadows) o << "lightshadows 0\n";
            o << "end\n";
            continue;
        }
        if (e.kind == Kind::Part) o << "shape " << shapeKey(e.shape) << "\n";
        if (e.kind == Kind::MeshPart) o << "mesh " << e.mesh << "\n";
        if (!e.texture.empty()) o << "texture " << e.texture << "\n";
        o << "texscale " << e.texScale << "\n";
        if (e.material || e.roughness != 0.45f || e.metalness != 0) o << "material " << e.material << " " << e.roughness << " " << e.metalness << "\n";
        if (!e.normalMap.empty()) o << "normalmap " << e.normalMap << "\n";
        o << "solid " << (e.solid ? 1 : 0) << "\n";
        o << "checker " << e.checker << "\n";
        o << "glow " << (e.glow ? 1 : 0) << "\n";
        if (e.transparency != 0 || e.material == 6) o << "transparency " << e.transparency << "\n";
        o << "shadow " << (e.castShadow ? 1 : 0) << "\n";
        o << "behavior " << (int)e.behavior << "\n";
        o << "frozen " << (e.frozen ? 1 : 0) << "\n";
        o << "end\n";
    }
    return o.str();
}

bool Scene::deserialize(const std::string& text) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("SLC_SCENE", 0) != 0) return false;
    Scene s;
    s.clear();
    Entity cur;
    bool sawTransparency = false;   // glass from before 0.20 has no transparency line: it was always see-through
    bool inEntity = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string key = line.substr(0, line.find(' '));
        std::string rest = line.size() > key.size() ? line.substr(key.size() + 1) : "";
        const char* r = rest.c_str();
        vec3 v;
        auto readVec = [&](const char* t) { v = {}; std::sscanf(t, "%f %f %f", &v.x, &v.y, &v.z); return v; };
        if (key == "environment") {  // version 1 scenes: preset + fog multiplier
            int preset = 0;
            float fog = 1.0f;
            std::sscanf(r, "%d %f", &preset, &fog);
            if (preset < 0 || preset >= PRESET_COUNT) preset = 0;
            applyPreset(s.lighting, preset);
            s.lighting.fogDensity *= fog;
        } else if (key == "workspace") {
            float g;
            if (std::sscanf(r, "gravity %f", &g) == 1) s.gravity = g;
            if (std::sscanf(r, "drawdistance %f", &g) == 1) s.drawDistance = clampf(g, 50, 5000);
        } else if (key == "lighting") {
            std::string k2 = rest.substr(0, rest.find(' '));
            const char* r2 = rest.size() > k2.size() ? r + k2.size() + 1 : "";
            Lighting& l = s.lighting;
            if (k2 == "preset") l.preset = std::atoi(r2);
            else if (k2 == "sun") std::sscanf(r2, "%f %f %f", &l.sunYaw, &l.sunPitch, &l.sunBrightness);
            else if (k2 == "sunColor") l.sunColor = readVec(r2);
            else if (k2 == "ambient") l.ambient = readVec(r2);
            else if (k2 == "skyTop") l.skyTop = readVec(r2);
            else if (k2 == "skyHorizon") l.skyHorizon = readVec(r2);
            else if (k2 == "fogColor") l.fogColor = readVec(r2);
            else if (k2 == "fogDensity") l.fogDensity = (float)std::atof(r2);
            else if (k2 == "shadows") {
                int on = 1;
                std::sscanf(r2, "%d %f %f", &on, &l.shadowStrength, &l.shadowSoftness);
                l.shadows = on != 0;
            }
            else if (k2 == "sunDisc") l.sunDisc = std::atoi(r2) != 0;
            else if (k2 == "rays") std::sscanf(r2, "%f %f %f", &l.sunRays, &l.bounceLight, &l.contactShadows);
            else if (k2 == "picture") {
                int refl = 1;
                std::sscanf(r2, "%f %f %f %d %f %f %f %f", &l.exposure, &l.bloom, &l.ao, &refl, &l.contrast, &l.saturation,
                            &l.temperature, &l.vignette);
                l.reflections = refl != 0;
            }
        }
        else if (key == "entity") { cur = Entity(); cur.id = 0; inEntity = true; sawTransparency = false; }
        else if (!inEntity) continue;
        else if (key == "id") cur.id = std::atoi(r);
        else if (key == "class") {
            for (int i = 0; i < (int)Kind::Count; ++i)
                if (rest == kindKey((Kind)i)) cur.kind = (Kind)i;
        }
        else if (key == "parent") cur.parent = std::atoi(r);
        else if (key == "name") cur.name = rest;
        else if (key == "shape") {
            for (int i = 0; i < (int)Shape::Count; ++i)
                if (rest == shapeKey((Shape)i)) cur.shape = (Shape)i;
        }
        else if (key == "mesh") cur.mesh = rest;
        else if (key == "line") cur.source += rest + "\n";
        else if (key == "texture") cur.texture = rest;
        else if (key == "texscale") cur.texScale = (float)std::atof(r);
        else if (key == "material") {
            std::sscanf(r, "%d %f %f", &cur.material, &cur.roughness, &cur.metalness);
            if (cur.material < 0 || cur.material >= MATERIAL_COUNT) cur.material = 0;
        }
        else if (key == "normalmap") cur.normalMap = rest;
        else if (key == "pos") cur.pos = readVec(r);
        else if (key == "rot") cur.rot = readVec(r);
        else if (key == "scale") cur.scale = readVec(r);
        else if (key == "color") cur.color = readVec(r);
        else if (key == "solid") cur.solid = std::atoi(r) != 0;
        else if (key == "visible") cur.visible = std::atoi(r) != 0;
        else if (key == "checker") cur.checker = (float)std::atof(r);
        else if (key == "glow") cur.glow = std::atoi(r) != 0;
        else if (key == "transparency") { cur.transparency = clampf((float)std::atof(r), 0, 1); sawTransparency = true; }
        else if (key == "shadow") cur.castShadow = std::atoi(r) != 0;
        else if (key == "brightness") cur.brightness = (float)std::atof(r);
        else if (key == "range") cur.range = (float)std::atof(r);
        else if (key == "lightshadows") cur.lightShadows = std::atoi(r) != 0;
        else if (key == "spot") { cur.spot = true; cur.spotAngle = (float)std::atof(r); }
        else if (key == "frozen") cur.frozen = std::atoi(r) != 0;
        else if (key == "vehicle") {
            Entity::VehicleCfg& v = cur.veh;
            cur.vehicle = true;
            std::istringstream vs(rest);
            vs >> v.mass >> v.driveForce >> v.topSpeed >> v.gears >> v.driveBias >> v.brakeForce >> v.brakeBias >> v.handbrake >>
                v.steerLock >> v.gripMax >> v.gripMin >> v.slipAngle >> v.stiffness >> v.damping >> v.travel >> v.antiRoll >>
                v.downforce >> v.rollCentre >> v.comOffset.x >> v.comOffset.y >> v.comOffset.z >> v.mode;
            v.gears = std::max(1, std::min(8, v.gears));
        }
        else if (key == "colorend") cur.colorEnd = readVec(r);
        else if (key == "rate") cur.rate = (float)std::atof(r);
        else if (key == "burst") cur.burst = std::atoi(r);
        else if (key == "life") std::sscanf(r, "%f %f", &cur.lifeMin, &cur.lifeMax);
        else if (key == "speed") std::sscanf(r, "%f %f", &cur.speedMin, &cur.speedMax);
        else if (key == "spread") cur.spread = (float)std::atof(r);
        else if (key == "dir") cur.dir = readVec(r);
        else if (key == "fxgravity") cur.fxGravity = (float)std::atof(r);
        else if (key == "drag") cur.drag = (float)std::atof(r);
        else if (key == "size") std::sscanf(r, "%f %f", &cur.sizeStart, &cur.sizeEnd);
        else if (key == "alpha") std::sscanf(r, "%f %f", &cur.alphaStart, &cur.alphaEnd);
        else if (key == "look") cur.look = std::max(0, std::min(2, std::atoi(r)));
        else if (key == "area") cur.area = readVec(r);
        else if (key == "limit") cur.limit = std::max(1, std::min(5000, std::atoi(r)));
        else if (key == "length") cur.length = std::max(0.05f, (float)std::atof(r));
        else if (key == "animspeed") cur.animSpeed = (float)std::atof(r);
        else if (key == "track") { cur.tracks.push_back(AnimTrack()); cur.tracks.back().target = rest; }
        else if (key == "key" && !cur.tracks.empty()) {
            AnimKey k;
            int n = std::sscanf(r, "%f %f %f %f %f %f %f %f %f %f %f %d", &k.t, &k.dpos.x, &k.dpos.y, &k.dpos.z, &k.q[0], &k.q[1],
                                &k.q[2], &k.q[3], &k.dscale.x, &k.dscale.y, &k.dscale.z, &k.ease);
            if (n >= 11) cur.tracks.back().keys.push_back(k);
        }
        else if (key == "audio") cur.audio = rest;
        else if (key == "volume") cur.volume = (float)std::atof(r);
        else if (key == "pitch") cur.pitch = (float)std::atof(r);
        else if (key == "looped") cur.looped = std::atoi(r) != 0;
        else if (key == "autoplay") cur.autoplay = std::atoi(r) != 0;
        else if (key == "gpos") std::sscanf(r, "%f %f %f %f", &cur.gpos.sx, &cur.gpos.ox, &cur.gpos.sy, &cur.gpos.oy);
        else if (key == "gsize") std::sscanf(r, "%f %f %f %f", &cur.gsize.sx, &cur.gsize.ox, &cur.gsize.sy, &cur.gsize.oy);
        else if (key == "anchor") std::sscanf(r, "%f %f", &cur.anchor.x, &cur.anchor.y);
        else if (key == "bgalpha") cur.bgAlpha = (float)std::atof(r);
        else if (key == "border") cur.border = (float)std::atof(r);
        else if (key == "bordercolor") cur.borderColor = readVec(r);
        else if (key == "text") cur.text = rest;
        else if (key == "textcolor") cur.textColor = readVec(r);
        else if (key == "texttransparency") cur.textTransparency = clampf((float)std::atof(r), 0, 1);
        else if (key == "textsize") cur.textSize = std::max(0.5f, std::min(16.0f, (float)std::atof(r)));
        else if (key == "font") cur.font = std::max(0, std::min(4, std::atoi(r)));
        else if (key == "zindex") cur.zindex = std::atoi(r);
        else if (key == "grot") cur.grot = (float)std::atof(r);
        else if (key == "clipchildren") cur.clipChildren = std::atoi(r) != 0;
        else if (key == "scrollable") cur.scrollable = std::atoi(r) != 0;
        else if (key == "mousepass") cur.mousePass = std::atoi(r) != 0;
        else if (key == "placeholder") cur.placeholder = rest;
        else if (key == "numbersonly") cur.numbersOnly = std::atoi(r) != 0;
        else if (key == "module") cur.module = std::atoi(r) != 0;
        else if (key == "align") cur.align = std::max(0, std::min(2, std::atoi(r)));
        else if (key == "behavior") {
            int b = std::atoi(r);
            cur.behavior = (b >= 0 && b < (int)Behavior::Count) ? (Behavior)b : Behavior::None;
        }
        else if (key == "end") {
            if (cur.kind == Kind::Light) { cur.scale = {0.4f, 0.4f, 0.4f}; cur.solid = false; cur.castShadow = false; }
            if (cur.kind == Kind::Part && cur.shape == Shape::Spawn) cur.castShadow = false;
            if (cur.kind == Kind::Script || cur.kind == Kind::Sound || cur.kind == Kind::Animation || cur.isGui()) { cur.solid = false; cur.castShadow = false; }
            if (cur.kind == Kind::Effect) { cur.scale = {0.4f, 0.4f, 0.4f}; cur.solid = false; cur.castShadow = false; }
            if (cur.material == 6 && !sawTransparency && cur.isGeometry()) cur.transparency = 0.7f;
            if (cur.id <= 0 || s.indexOf(cur.id) >= 0) cur.id = 0;  // missing or duplicate id -> new one
            s.entities.push_back(cur);
            inEntity = false;
        }
    }
    if (s.lighting.preset < 0 || s.lighting.preset >= PRESET_COUNT) s.lighting.preset = 0;
    s.nextId = 1;
    for (const Entity& e : s.entities) if (e.id >= s.nextId) s.nextId = e.id + 1;
    for (Entity& e : s.entities) if (e.id == 0) e.id = s.nextId++;
    s.invalidateIndex();
    // repair the tree: unknown parents and loops go back to Workspace
    for (Entity& e : s.entities) {
        if (e.parent == LIGHTING || e.parent == NO_PARENT || (!isService(e.parent) && (s.indexOf(e.parent) < 0 || e.parent == e.id)))
            e.parent = WORKSPACE;
    }
    for (Entity& e : s.entities)
        if (!isService(e.parent) && s.isAncestor(e.id, e.parent)) e.parent = WORKSPACE;
    s.refresh();
    *this = s;
    return true;
}

bool Scene::save(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << serialize();
    return (bool)f;
}

bool Scene::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    return deserialize(ss.str());
}

// ---------------------------------------------------------------- collisions and picking

bool Scene::collides(const AABB& box, int ignore) const {
    return overlapping(box, ignore) != 0;
}

int Scene::overlapping(const AABB& box, int ignore) const {
    for (const Entity& e : entities) {
        if (!e.live || !e.isGeometry() || !e.solid || e.collected || e.id == ignore) continue;  // invisible objects are still solid (invisible walls)
        if (e.kind == Kind::Part && (e.shape == Shape::Spawn || e.shape == Shape::Ramp)) continue;
        if (e.bounds().overlaps(box)) return e.id;
    }
    return 0;
}

const Entity* Scene::spawn() const {
    for (const Entity& e : entities)
        if (e.live && e.kind == Kind::Part && e.shape == Shape::Spawn) return &e;
    return nullptr;
}

std::vector<PointLight> Scene::pointLights() const {
    std::vector<PointLight> out;
    for (const Entity& e : entities)
        if (e.live && e.kind == Kind::Light && e.visible && e.brightness > 0)
        {
            PointLight p;
            p.pos = e.pos;
            p.color = e.color * e.brightness;
            p.range = e.range;
            p.spot = e.spot;
            p.angle = e.spotAngle;
            p.dir = e.spotDirection();
            p.shadows = e.lightShadows;
            out.push_back(p);
        }
    return out;
}

bool rayBox(const vec3& o, const vec3& d, const vec3& bmin, const vec3& bmax, float& tHit) {
    float t0 = -1e30f, t1 = 1e30f;
    for (int a = 0; a < 3; ++a) {
        float oa = (&o.x)[a], da = (&d.x)[a];
        float mn = (&bmin.x)[a], mx = (&bmax.x)[a];
        if (std::fabs(da) < 1e-9f) {
            if (oa < mn || oa > mx) return false;
            continue;
        }
        float ta = (mn - oa) / da, tb = (mx - oa) / da;
        if (ta > tb) { float t = ta; ta = tb; tb = t; }
        if (ta > t0) t0 = ta;
        if (tb < t1) t1 = tb;
        if (t0 > t1) return false;
    }
    if (t1 < 0) return false;
    tHit = t0 >= 0 ? t0 : t1;
    return true;
}

int Scene::pick(const vec3& origin, const vec3& dir, bool includeLights, float* outDist) const {
    int best = -1;
    float bestT = 1e30f;
    for (size_t i = 0; i < entities.size(); ++i) {
        const Entity& e = entities[i];
        if (!e.live || !(e.isGeometry() || (includeLights && e.isMarker()))) continue;
        // transform the ray into object space, where the object fits its local box
        mat4 inv = e.model().inverse();
        vec3 lo = inv.transformPoint(origin);
        vec3 ld = inv.transformDir(dir);
        vec3 lmin, lmax;
        e.localBounds(lmin, lmax);
        float t;
        if (rayBox(lo, ld, lmin, lmax, t)) {
            // distance in world space
            vec3 hit = e.model().transformPoint(lo + ld * t);
            float wt = length(hit - origin);
            if (wt < bestT) { bestT = wt; best = (int)i; }
        }
    }
    if (outDist) *outDist = bestT;
    return best;
}

// ---------------------------------------------------------------- a car

int Scene::addCar(const vec3& at, float yawDeg, int parent, const vec3& color) {
    Entity& car = add(Kind::Model, Shape::Cube, parent);
    car.name = uniqueName("Car");
    car.vehicle = true;
    car.frozen = false;
    int id = car.id;
    float yr = -yawDeg * PI / 180.0f;
    auto place = [&](const vec3& local) {   // turned around Y like the car
        float c = std::cos(yr), s = std::sin(yr);
        return at + vec3(local.x * c + local.z * s, local.y, -local.x * s + local.z * c);
    };
    auto part = [&](const char* name, Shape sh, const vec3& local, const vec3& size, const vec3& col, int mat, float rz = 0) {
        Entity& e = add(Kind::Part, sh, id);
        e.name = name;
        e.pos = place(local);
        e.scale = size;
        e.rot = {0, yawDeg, rz};
        e.color = col;
        applyMaterial(e, mat);
        e.frozen = true;
        return e.id;
    };
    int body = part("Body", Shape::Cube, {0, 0.78f, 0}, {1.9f, 0.55f, 4.4f}, color, 1);
    find(body)->roughness = 0.22f;
    part("Cabin", Shape::Cube, {0, 1.28f, 0.25f}, {1.65f, 0.5f, 2.1f}, {0.12f, 0.14f, 0.18f}, 6);
    part("Bumper Front", Shape::Cube, {0, 0.62f, -2.22f}, {1.95f, 0.22f, 0.12f}, {0.75f, 0.75f, 0.78f}, 1);
    part("Bumper Rear", Shape::Cube, {0, 0.62f, 2.22f}, {1.95f, 0.22f, 0.12f}, {0.75f, 0.75f, 0.78f}, 1);
    int hl = part("Headlight L", Shape::Cube, {-0.62f, 0.82f, -2.2f}, {0.38f, 0.14f, 0.06f}, {1, 0.97f, 0.85f}, 8);
    int hr = part("Headlight R", Shape::Cube, {0.62f, 0.82f, -2.2f}, {0.38f, 0.14f, 0.06f}, {1, 0.97f, 0.85f}, 8);
    int tl = part("Taillight L", Shape::Cube, {-0.65f, 0.82f, 2.2f}, {0.36f, 0.12f, 0.06f}, {1, 0.08f, 0.05f}, 8);
    int tr = part("Taillight R", Shape::Cube, {0.65f, 0.82f, 2.2f}, {0.36f, 0.12f, 0.06f}, {1, 0.08f, 0.05f}, 8);
    for (int l : {hl, hr, tl, tr}) find(l)->solid = false;
    const char* names[4] = {"Wheel FL", "Wheel FR", "Wheel RL", "Wheel RR"};
    for (int i = 0; i < 4; ++i) {
        float x = (i & 1) ? 0.95f : -0.95f, z = (i & 2) ? 1.42f : -1.42f;
        int w = part(names[i], Shape::Cylinder, {x, 0.37f, z}, {0.74f, 0.3f, 0.74f}, {0.07f, 0.07f, 0.08f}, 0, 90);
        find(w)->roughness = 0.9f;
        find(w)->solid = false;
    }
    find(id)->pos = place({0, 0.8f, 0});
    return id;
}

// ---------------------------------------------------------------- the PHSX Test template

void Scene::makePhysicsTest() {
    clear();
    gravity = 20.0f;
    drawDistance = 1000.0f;
    applyPreset(lighting, 0);
    lighting.sunRays = 0.6f;
    lighting.fogDensity = 0.0035f;
    auto part = [&](const std::string& name, Shape sh, const vec3& pos, const vec3& size, const vec3& col, int mat, int parent = WORKSPACE,
                    float yaw = 0) -> Entity& {
        Entity& e = add(Kind::Part, sh, parent);
        e.name = name;
        e.pos = pos;
        e.scale = size;
        e.rot = {0, yaw, 0};
        e.color = col;
        applyMaterial(e, mat);
        return e;
    };
    auto group = [&](const std::string& name, Kind k = Kind::Folder) { Entity& g = add(k, Shape::Cube); g.name = name; return g.id; };

    // the ground
    part("Ground", Shape::Cube, {0, -0.5f, 0}, {420, 1, 420}, {0.36f, 0.55f, 0.28f}, 10);

    // the race track: an oval, 14 m wide, two straights and two curves
    int track = group("Race track");
    const vec3 asphalt{0.22f, 0.22f, 0.24f};
    const float R = 42, L = 120, W = 14;
    part("Straight East", Shape::Cube, {R, 0.1f, 0}, {W, 0.2f, L + 0.5f}, asphalt, 4, track);
    part("Straight West", Shape::Cube, {-R, 0.1f, 0}, {W, 0.2f, L + 0.5f}, asphalt, 4, track);
    const int N = 18;
    for (int side = 0; side < 2; ++side) {
        float cz = side ? L * 0.5f : -L * 0.5f;
        for (int i = 0; i < N; ++i) {
            float a0 = PI * i / N, a1 = PI * (i + 1) / N, am = (a0 + a1) * 0.5f;
            // around the end of the oval: x = R cos, z = cz -/+ R sin
            float sgn = side ? 1.0f : -1.0f;
            vec3 c{R * std::cos(am), 0.1f, cz + sgn * R * std::sin(am)};
            float chord = 2 * (R + W * 0.5f) * std::sin((a1 - a0) * 0.5f) + 0.6f;
            vec3 tangent{-std::sin(am), 0, sgn * std::cos(am)};
            float yaw = std::atan2(tangent.x, -tangent.z) * 180.0f / PI;
            part("Curve", Shape::Cube, c, {W, 0.2f, chord}, asphalt, 4, track, yaw);
            // kerbs on the inside, red and white
            vec3 kc{(R - W * 0.5f - 0.5f) * std::cos(am), 0.12f, cz + sgn * (R - W * 0.5f - 0.5f) * std::sin(am)};
            Entity& k = part("Kerb", Shape::Cube, kc, {1.0f, 0.24f, chord * (R - W * 0.5f) / (R + W * 0.5f)},
                             i % 2 ? vec3(0.9f, 0.9f, 0.9f) : vec3(0.85f, 0.12f, 0.1f), 0, track, yaw);
            (void)k;
        }
    }
    part("Start line", Shape::Cube, {R, 0.205f, 20}, {W, 0.02f, 1.2f}, {0.95f, 0.95f, 0.95f}, 0, track).solid = false;
    // a jump on the west straight (cars go north on the east side, south on the west side)
    part("Jump", Shape::Ramp, {-R, 0.95f, -10}, {8, 1.5f, 10}, {0.85f, 0.6f, 0.15f}, 4, track, 180);
    part("Landing", Shape::Ramp, {-R, 0.95f, 14}, {8, 1.5f, 10}, {0.85f, 0.6f, 0.15f}, 4, track);
    // traffic cones to knock over on the east straight
    int cones = group("Cones");
    for (int i = 0; i < 10; ++i) {
        Entity& c = part("Cone", Shape::Cylinder, {R + ((i % 2) ? 2.5f : -2.5f), 0.6f, -14.0f - i * 5.0f}, {0.45f, 0.8f, 0.45f},
                         {1.0f, 0.45f, 0.08f}, 0, cones);
        c.frozen = false;
    }

    // surfaces in the middle: concrete, sand and ice (drive onto them from the track)
    part("Skid pad (concrete)", Shape::Cube, {0, -0.38f, -25}, {40, 1, 30}, {0.6f, 0.6f, 0.6f}, 4);
    part("Sand", Shape::Cube, {-8, -0.38f, 15}, {20, 1, 24}, {0.86f, 0.76f, 0.52f}, 11);
    part("Ice", Shape::Cube, {14, -0.38f, 15}, {20, 1, 24}, {0.78f, 0.9f, 1.0f}, 9);

    // a wall of crates to drive through, and a pyramid of crates
    int crates = group("Crates");
    for (int row = 0; row < 4; ++row)
        for (int i = 0; i < 6; ++i) {
            Entity& c = part("Crate", Shape::Cube, {-R - 5 + i * 1.65f + (row % 2) * 0.8f, 0.4f + 0.81f + row * 0.81f, -48},
                             {1.6f, 0.8f, 0.8f}, {0.62f, 0.42f, 0.22f}, 2, crates);
            c.frozen = false;
        }
    for (int lvl = 0; lvl < 5; ++lvl)
        for (int i = 0; i < 5 - lvl; ++i) {
            Entity& c = part("Crate", Shape::Cube, {64.0f + i * 1.05f + lvl * 0.525f, 0.5f + lvl * 1.0f, 38}, {1, 1, 1},
                             {0.55f, 0.37f, 0.2f}, 2, crates);
            c.frozen = false;
        }
    // balls on a slope
    part("Ball slope", Shape::Ramp, {72, 2.5f, 20}, {8, 5, 12}, {0.5f, 0.55f, 0.6f}, 4, WORKSPACE, 0);
    for (int i = 0; i < 6; ++i) {
        Entity& b = part("Ball", Shape::Sphere, {69.5f + i * 1.0f, 5.8f + (i % 2) * 0.4f, 15.5f}, {0.8f, 0.8f, 0.8f},
                         i % 2 ? vec3(0.95f, 0.2f, 0.25f) : vec3(0.25f, 0.5f, 0.95f), i % 3 == 0 ? 1 : 0);
        b.frozen = false;
    }

    // the parkour course, east of the track: stairs, gaps, a beam, a moving platform, a tower
    int pk = group("Parkour");
    const vec3 stone{0.55f, 0.55f, 0.58f}, hi{0.95f, 0.65f, 0.2f};
    for (int i = 0; i < 6; ++i) part("Step", Shape::Cube, {62, 0.25f + i * 0.5f, -5.0f - i * 1.2f}, {4, 0.5f + i * 1.0f, 1.2f}, stone, 3, pk).pos.y = (0.5f + i * 1.0f) * 0.5f;
    float y = 6.0f;
    float z = -16;
    const float gaps[5] = {2.0f, 2.5f, 3.0f, 3.5f, 4.0f};
    part("Platform", Shape::Cube, {62, y - 0.25f, -14}, {4, 0.5f, 3}, hi, 4, pk);
    for (int i = 0; i < 5; ++i) {
        z -= gaps[i] + 3;
        part("Platform", Shape::Cube, {62, y - 0.25f + i * 0.5f, z}, {3, 0.5f, 3}, i % 2 ? hi : stone, 4, pk);
    }
    float zb = z - 3;
    part("Beam", Shape::Cube, {62, y + 2 - 0.15f, zb - 5}, {0.5f, 0.3f, 10}, {0.62f, 0.42f, 0.22f}, 2, pk);
    Entity& lift = part("Moving platform", Shape::Cube, {62, y + 2, zb - 13}, {3, 0.5f, 3}, {0.3f, 0.7f, 1.0f}, 1, pk);
    lift.behavior = Behavior::Bob;
    part("Ramp up", Shape::Ramp, {62, y + 3.5f, zb - 20}, {4, 3, 8}, stone, 3, pk, 180);
    Entity& top = part("Tower top", Shape::Cube, {62, y + 4.75f, zb - 28}, {6, 0.5f, 6}, hi, 4, pk);
    (void)top;
    part("Goal", Shape::Cylinder, {62, y + 5.1f, zb - 28}, {2, 0.2f, 2}, {0.3f, 1.0f, 0.4f}, 8, pk).behavior = Behavior::Goal;
    // crates on the tower, to push off
    for (int i = 0; i < 3; ++i) {
        Entity& c = part("Crate", Shape::Cube, {60.5f + i * 1.5f, y + 5.5f, zb - 26}, {1, 1, 1}, {0.62f, 0.42f, 0.22f}, 2, pk);
        c.frozen = false;
    }

    // the player and the car
    Entity& s = add(Kind::Part, Shape::Spawn);
    s.name = "Player start";
    s.pos = {54, 0.9f, 22};
    s.rot = {0, -90, 0};
    addCar({R, 0.2f, 24}, 0);
    addCar({R - 4, 0.2f, 30}, 0, WORKSPACE, {0.15f, 0.35f, 0.85f});

    // a short welcome
    Entity& sc = add(Kind::Script, Shape::Cube);
    sc.name = "Welcome";
    sc.source =
        "message(\"PHSX Test\", 3)\n"
        "print(\"Walk to a car and press E to drive\")\n"
        "print(\"Cars: W S gas / brake, A D steer, Space handbrake, E get out\")\n"
        "print(\"Try the jump, the cones, the crate wall, sand and ice in the middle\")\n"
        "print(\"Parkour: east of the track, up the stairs to the green goal\")\n";
    refresh();
}

// ---------------------------------------------------------------- fingerprint (fast change detection)

namespace {
struct Fnv {
    unsigned long long h = 1469598103934665603ULL;
    void bytes(const void* p, size_t n) {
        const unsigned char* b = (const unsigned char*)p;
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ULL; }
    }
    void f(float v) { bytes(&v, sizeof v); }
    void i(int v) { bytes(&v, sizeof v); }
    void b(bool v) { unsigned char c = v ? 1 : 0; bytes(&c, 1); }
    void v3(const vec3& v) { f(v.x); f(v.y); f(v.z); }
    void str(const std::string& t) { i((int)t.size()); bytes(t.data(), t.size()); }
    void ud(const UDim2& u) { f(u.sx); f(u.ox); f(u.sy); f(u.oy); }
};
}

unsigned long long Scene::fingerprint() const {
    static_assert(std::is_trivially_copyable<Lighting>::value, "Lighting is hashed as bytes");
    Fnv h;
    h.bytes(&lighting, sizeof lighting);
    h.f(gravity); h.f(drawDistance); h.i(nextId); h.i((int)entities.size());
    for (const Entity& e : entities) {
        h.i(e.id); h.str(e.name); h.i((int)e.kind); h.i(e.parent);
        h.v3(e.pos); h.v3(e.rot); h.v3(e.scale);
        h.i((int)e.shape); h.str(e.mesh); h.v3(e.color); h.str(e.texture); h.f(e.texScale);
        h.i(e.material); h.f(e.roughness); h.f(e.metalness); h.str(e.normalMap); h.f(e.checker);
        h.b(e.glow); h.b(e.castShadow); h.b(e.solid); h.b(e.visible); h.i((int)e.behavior);
        h.f(e.brightness); h.f(e.range); h.b(e.spot); h.f(e.spotAngle); h.b(e.lightShadows);
        h.str(e.source); h.b(e.frozen); h.b(e.vehicle); h.f(e.transparency);
        if (e.vehicle) h.bytes(&e.veh, sizeof e.veh);
        if (e.kind == Kind::Sound) { h.str(e.audio); h.f(e.volume); h.f(e.pitch); h.b(e.looped); h.b(e.autoplay); }
        if (e.isGui()) {
            h.ud(e.gpos); h.ud(e.gsize); h.v3(e.anchor); h.f(e.bgAlpha); h.str(e.text); h.v3(e.textColor); h.f(e.textTransparency); h.f(e.textSize);
            h.i(e.align); h.f(e.border); h.v3(e.borderColor); h.i(e.font); h.i(e.zindex); h.f(e.grot); h.b(e.clipChildren);
            h.b(e.scrollable); h.f(e.scrollY); h.b(e.mousePass); h.str(e.placeholder); h.b(e.numbersOnly);
        }
        h.b(e.module);
        if (e.kind == Kind::Effect) {
            h.f(e.rate); h.i(e.burst); h.f(e.lifeMin); h.f(e.lifeMax); h.f(e.speedMin); h.f(e.speedMax); h.f(e.spread); h.v3(e.dir);
            h.f(e.fxGravity); h.f(e.drag); h.f(e.sizeStart); h.f(e.sizeEnd); h.v3(e.colorEnd); h.f(e.alphaStart); h.f(e.alphaEnd);
            h.i(e.look); h.v3(e.area); h.i(e.limit);
        }
        if (e.kind == Kind::Animation) {
            h.f(e.length); h.f(e.animSpeed); h.i((int)e.tracks.size());
            for (const AnimTrack& t : e.tracks) {
                h.str(t.target); h.i((int)t.keys.size());
                for (const AnimKey& k : t.keys) { h.f(k.t); h.v3(k.dpos); h.bytes(k.q, sizeof k.q); h.v3(k.dscale); h.i(k.ease); }
            }
        }
    }
    return h.h;
}
