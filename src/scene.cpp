#include "scene.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <cctype>
#include <fstream>

static const float DEG = PI / 180.0f;

const char* shapeName(Shape s) {
    switch (s) {
        case Shape::Cube:     return "KRYCHLE";
        case Shape::Sphere:   return "KOULE";
        case Shape::Cylinder: return "VALEC";
        case Shape::Pyramid:  return "JEHLAN";
        case Shape::Ramp:     return "RAMPA";
        case Shape::Spawn:    return "START HRACE";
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
        case Behavior::None:    return "ZADNE";
        case Behavior::Rotate:  return "TOCENI";
        case Behavior::Bob:     return "HOUPANI";
        case Behavior::Collect: return "SBERATELNY";
        case Behavior::Lava:    return "LAVA (RESTART)";
        case Behavior::Goal:    return "CIL (VYHRA)";
        default:                return "?";
    }
}

const char* environmentName(int p) {
    switch (p) {
        case 0: return "DEN";
        case 1: return "ZAPAD SLUNCE";
        case 2: return "NOC";
        case 3: return "MLHA";
    }
    return "?";
}

Light makeLight(const Environment& env) {
    Light l;
    switch (env.preset) {
        case 1: // zapad
            l.sunDir = normalize(vec3(-0.6f, 0.25f, -0.5f));
            l.sunColor = {1.0f, 0.62f, 0.35f};
            l.ambient = {0.34f, 0.28f, 0.36f};
            l.skyTop = {0.22f, 0.25f, 0.50f};
            l.skyHorizon = {0.98f, 0.60f, 0.38f};
            l.fogColor = {0.85f, 0.58f, 0.45f};
            l.fogDensity = 0.014f;
            break;
        case 2: // noc
            l.sunDir = normalize(vec3(0.3f, 0.7f, -0.4f));
            l.sunColor = {0.10f, 0.12f, 0.20f};
            l.ambient = {0.06f, 0.07f, 0.11f};
            l.skyTop = {0.01f, 0.01f, 0.03f};
            l.skyHorizon = {0.04f, 0.05f, 0.09f};
            l.fogColor = {0.02f, 0.02f, 0.04f};
            l.fogDensity = 0.045f;
            l.sunDisc = false;
            break;
        case 3: // mlha
            l.sunDir = normalize(vec3(0.2f, 0.9f, 0.3f));
            l.sunColor = {0.45f, 0.47f, 0.50f};
            l.ambient = {0.50f, 0.52f, 0.55f};
            l.skyTop = {0.62f, 0.64f, 0.67f};
            l.skyHorizon = {0.70f, 0.71f, 0.73f};
            l.fogColor = {0.70f, 0.71f, 0.73f};
            l.fogDensity = 0.06f;
            l.sunDisc = false;
            break;
        default: break; // den = vychozi hodnoty
    }
    l.fogDensity *= env.fog;
    return l;
}

mat4 Entity::model() const {
    return mat4::translate(pos) * mat4::rotateY(-rot.y * DEG) * mat4::rotateX(rot.x * DEG) *
           mat4::rotateZ(rot.z * DEG) * mat4::scale(scale);
}

AABB Entity::bounds() const {
    if (rot.x == 0 && rot.y == 0 && rot.z == 0) {
        vec3 h = scale * 0.5f;
        return {pos - h, pos + h};
    }
    mat4 m = model();
    AABB b{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
    for (int i = 0; i < 8; ++i) {
        vec3 c{(i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f};
        vec3 p = m.transformPoint(c);
        b.min = {std::fmin(b.min.x, p.x), std::fmin(b.min.y, p.y), std::fmin(b.min.z, p.z)};
        b.max = {std::fmax(b.max.x, p.x), std::fmax(b.max.y, p.y), std::fmax(b.max.z, p.z)};
    }
    return b;
}

// ---------------------------------------------------------------- sprava objektu

std::string Scene::uniqueName(const std::string& base) const {
    for (int n = 1;; ++n) {
        std::string name = base + " " + std::to_string(n);
        bool used = false;
        for (const Entity& e : entities)
            if (e.name == name) { used = true; break; }
        if (!used) return name;
    }
}

Entity& Scene::add(Shape shape) {
    Entity e;
    e.id = nextId++;
    e.shape = shape;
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
            break;
        default: break;
    }
    std::string base = shapeName(shape);
    // "KRYCHLE" -> "Krychle"
    for (size_t i = 1; i < base.size(); ++i) base[i] = (char)std::tolower((unsigned char)base[i]);
    e.name = uniqueName(base);
    entities.push_back(e);
    return entities.back();
}

Entity& Scene::addCopy(const Entity& src) {
    Entity e = src;
    e.id = nextId++;
    std::string base = src.name;
    size_t sp = base.find_last_of(' ');
    if (sp != std::string::npos && sp + 1 < base.size() &&
        base.find_first_not_of("0123456789", sp + 1) == std::string::npos)
        base = base.substr(0, sp);
    e.name = uniqueName(base);
    entities.push_back(e);
    return entities.back();
}

int Scene::indexOf(int id) const {
    for (size_t i = 0; i < entities.size(); ++i)
        if (entities[i].id == id) return (int)i;
    return -1;
}

Entity* Scene::find(int id) {
    int i = indexOf(id);
    return i >= 0 ? &entities[i] : nullptr;
}

void Scene::remove(int id) {
    int i = indexOf(id);
    if (i >= 0) entities.erase(entities.begin() + i);
}

void Scene::clear() {
    entities.clear();
    env = Environment();
    nextId = 1;
}

void Scene::makeDefault() {
    clear();
    Entity& g = add(Shape::Cube);
    g.name = "Zem";
    g.pos = {0, -0.5f, 0};
    g.scale = {40, 1, 40};
    g.color = {0.50f, 0.62f, 0.44f};
    g.checker = 0.5f;

    Entity& s = add(Shape::Spawn);
    s.pos = {0, 0.9f, 8};

    Entity& b1 = add(Shape::Cube);
    b1.pos = {-3, 0.5f, 0};
    b1.color = {0.75f, 0.52f, 0.32f};
    Entity& b2 = add(Shape::Cube);
    b2.pos = {-1.5f, 1.0f, -3};
    b2.scale = {2, 2, 2};
    b2.color = {0.75f, 0.52f, 0.32f};

    Entity& r = add(Shape::Ramp);
    r.pos = {4, 1, -1};
    r.scale = {3, 2, 5};

    Entity& p = add(Shape::Cube);
    p.name = "Plosina";
    p.pos = {4, 1.75f, -6};
    p.scale = {5, 0.5f, 5};
    p.color = {0.55f, 0.58f, 0.66f};
    p.checker = 1;

    Entity& k = add(Shape::Pyramid);
    k.name = "Krystal 1";
    k.pos = {4, 3.0f, -6};
    k.scale = {0.5f, 0.5f, 0.5f};
    k.color = {0.25f, 0.95f, 1.0f};
    k.glow = true;
    k.solid = false;
    k.behavior = Behavior::Collect;

    Entity& k2 = addCopy(k);
    k2.pos = {-1.5f, 2.6f, -3};

    Entity& sp = add(Shape::Sphere);
    sp.pos = {0, 1.5f, -8};
    sp.scale = {2, 2, 2};
    sp.behavior = Behavior::Bob;
}

// ---------------------------------------------------------------- ukladani

static void putVec(std::ostringstream& o, const char* key, const vec3& v) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%s %g %g %g\n", key, v.x, v.y, v.z);
    o << buf;
}

std::string Scene::serialize() const {
    std::ostringstream o;
    o << "SLC_SCENE 1\n";
    o << "environment " << env.preset << " " << env.fog << "\n";
    for (const Entity& e : entities) {
        o << "entity\n";
        o << "id " << e.id << "\n";
        o << "name " << e.name << "\n";
        o << "shape " << shapeKey(e.shape) << "\n";
        putVec(o, "pos", e.pos);
        putVec(o, "rot", e.rot);
        putVec(o, "scale", e.scale);
        putVec(o, "color", e.color);
        o << "solid " << (e.solid ? 1 : 0) << "\n";
        o << "visible " << (e.visible ? 1 : 0) << "\n";
        o << "checker " << e.checker << "\n";
        o << "glow " << (e.glow ? 1 : 0) << "\n";
        o << "behavior " << (int)e.behavior << "\n";
        o << "end\n";
    }
    return o.str();
}

bool Scene::deserialize(const std::string& text) {
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("SLC_SCENE", 0) != 0) return false;
    Scene s;
    Entity cur;
    bool inEntity = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string key = line.substr(0, line.find(' '));
        std::string rest = line.size() > key.size() ? line.substr(key.size() + 1) : "";
        const char* r = rest.c_str();
        vec3 v;
        auto readVec = [&]() { std::sscanf(r, "%f %f %f", &v.x, &v.y, &v.z); return v; };
        if (key == "environment") std::sscanf(r, "%d %f", &s.env.preset, &s.env.fog);
        else if (key == "entity") { cur = Entity(); cur.id = s.nextId++; inEntity = true; }
        else if (!inEntity) continue;
        else if (key == "id") { int id = std::atoi(r); if (id > 0) cur.id = id; }
        else if (key == "name") cur.name = rest;
        else if (key == "shape") {
            for (int i = 0; i < (int)Shape::Count; ++i)
                if (rest == shapeKey((Shape)i)) cur.shape = (Shape)i;
        }
        else if (key == "pos") cur.pos = readVec();
        else if (key == "rot") cur.rot = readVec();
        else if (key == "scale") cur.scale = readVec();
        else if (key == "color") cur.color = readVec();
        else if (key == "solid") cur.solid = std::atoi(r) != 0;
        else if (key == "visible") cur.visible = std::atoi(r) != 0;
        else if (key == "checker") cur.checker = (float)std::atof(r);
        else if (key == "glow") cur.glow = std::atoi(r) != 0;
        else if (key == "behavior") {
            int b = std::atoi(r);
            cur.behavior = (b >= 0 && b < (int)Behavior::Count) ? (Behavior)b : Behavior::None;
        }
        else if (key == "end") {
            if (s.indexOf(cur.id) >= 0) cur.id = 0;  // duplicitni id -> nove
            s.entities.push_back(cur);
            inEntity = false;
        }
    }
    if (s.env.preset < 0 || s.env.preset >= ENV_COUNT) s.env.preset = 0;
    s.nextId = 1;
    for (const Entity& e : s.entities) if (e.id >= s.nextId) s.nextId = e.id + 1;
    for (Entity& e : s.entities) if (e.id == 0) e.id = s.nextId++;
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

// ---------------------------------------------------------------- kolize a vyber

bool Scene::collides(const AABB& box) const {
    for (const Entity& e : entities) {
        if (!e.solid || e.collected) continue;  // i neviditelne objekty jsou pevne (neviditelne zdi)
        if (e.shape == Shape::Spawn || e.shape == Shape::Ramp) continue;
        if (e.bounds().overlaps(box)) return true;
    }
    return false;
}

const Entity* Scene::spawn() const {
    for (const Entity& e : entities)
        if (e.shape == Shape::Spawn) return &e;
    return nullptr;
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

int Scene::pick(const vec3& origin, const vec3& dir, float* outDist) const {
    int best = -1;
    float bestT = 1e30f;
    for (size_t i = 0; i < entities.size(); ++i) {
        const Entity& e = entities[i];
        // paprsek prevedeme do mistniho prostoru objektu, kde je objekt krychle -0.5..0.5
        mat4 inv = e.model().inverse();
        vec3 lo = inv.transformPoint(origin);
        vec3 ld = inv.transformDir(dir);
        float t;
        if (rayBox(lo, ld, {-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}, t)) {
            // vzdalenost ve svete
            vec3 hit = e.model().transformPoint(lo + ld * t);
            float wt = length(hit - origin);
            if (wt < bestT) { bestT = wt; best = (int)i; }
        }
    }
    if (outDist) *outDist = bestT;
    return best;
}
