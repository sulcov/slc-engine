// SLC Engine - physics: rigid bodies (sequential impulses) and raycast vehicles. See physics.h.
#include "physics.h"
#include <cstring>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>
#include <cstdio>
#include <cstdlib>

namespace physics {

static const float DEG = PI / 180.0f;

// ---------------------------------------------------------------- 3x3 matrices (row-major) and quaternions

struct M3 {
    float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    vec3 operator*(const vec3& v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    M3 operator*(const M3& b) const {
        M3 r;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) r.m[i][j] = m[i][0] * b.m[0][j] + m[i][1] * b.m[1][j] + m[i][2] * b.m[2][j];
        return r;
    }
    M3 operator+(const M3& b) const {
        M3 r;
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = m[i][j] + b.m[i][j];
        return r;
    }
    M3 scaled(float s) const {
        M3 r;
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = m[i][j] * s;
        return r;
    }
    M3 T() const {
        M3 r;
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i][j] = m[j][i];
        return r;
    }
    vec3 col(int c) const { return {m[0][c], m[1][c], m[2][c]}; }
    M3 inverse() const {
        const float (&a)[3][3] = m;
        float det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                    a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
        M3 r;
        if (std::fabs(det) < 1e-12f) { for (auto& row : r.m) for (float& v : row) v = 0; return r; }
        float id = 1.0f / det;
        r.m[0][0] = (a[1][1] * a[2][2] - a[1][2] * a[2][1]) * id;
        r.m[0][1] = (a[0][2] * a[2][1] - a[0][1] * a[2][2]) * id;
        r.m[0][2] = (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * id;
        r.m[1][0] = (a[1][2] * a[2][0] - a[1][0] * a[2][2]) * id;
        r.m[1][1] = (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * id;
        r.m[1][2] = (a[0][2] * a[1][0] - a[0][0] * a[1][2]) * id;
        r.m[2][0] = (a[1][0] * a[2][1] - a[1][1] * a[2][0]) * id;
        r.m[2][1] = (a[0][1] * a[2][0] - a[0][0] * a[2][1]) * id;
        r.m[2][2] = (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * id;
        return r;
    }
};

static M3 diag(float a, float b, float c) {
    M3 r;
    r.m[0][0] = a; r.m[1][1] = b; r.m[2][2] = c;
    r.m[0][1] = r.m[0][2] = r.m[1][0] = r.m[1][2] = r.m[2][0] = r.m[2][1] = 0;
    return r;
}
static M3 rotX(float a) { M3 r; float c = std::cos(a), s = std::sin(a); r.m[1][1] = c; r.m[1][2] = -s; r.m[2][1] = s; r.m[2][2] = c; return r; }
static M3 rotY(float a) { M3 r; float c = std::cos(a), s = std::sin(a); r.m[0][0] = c; r.m[0][2] = s; r.m[2][0] = -s; r.m[2][2] = c; return r; }
static M3 rotZ(float a) { M3 r; float c = std::cos(a), s = std::sin(a); r.m[0][0] = c; r.m[0][1] = -s; r.m[1][0] = s; r.m[1][1] = c; return r; }

static M3 fromEuler(const vec3& d) { return rotY(-d.y * DEG) * rotX(d.x * DEG) * rotZ(d.z * DEG); }

static vec3 toEuler(const M3& R) {
    float sb = clampf(-R.m[1][2], -1, 1);
    float B = std::asin(sb), A, C;
    if (std::fabs(std::cos(B)) > 1e-4f) {
        C = std::atan2(R.m[1][0], R.m[1][1]);
        A = std::atan2(R.m[0][2], R.m[2][2]);
    } else {
        C = 0;
        A = std::atan2(-R.m[2][0], R.m[0][0]);
    }
    return {B / DEG, -A / DEG, C / DEG};
}

void eulerToMatrix(const vec3& rotDeg, float out[9]) {
    M3 R = fromEuler(rotDeg);
    for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) out[c * 3 + r] = R.m[r][c];
}
vec3 matrixToEuler(const float in[9]) {
    M3 R;
    for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) R.m[r][c] = in[c * 3 + r];
    return toEuler(R);
}

struct Quat {
    float w = 1, x = 0, y = 0, z = 0;
    Quat operator*(const Quat& b) const {
        return {w * b.w - x * b.x - y * b.y - z * b.z, w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
                w * b.z + x * b.y - y * b.x + z * b.w};
    }
    void normalize() {
        float l = std::sqrt(w * w + x * x + y * y + z * z);
        if (l < 1e-9f) { w = 1; x = y = z = 0; return; }
        w /= l; x /= l; y /= l; z /= l;
    }
    M3 matrix() const {
        M3 r;
        r.m[0][0] = 1 - 2 * (y * y + z * z); r.m[0][1] = 2 * (x * y - w * z);     r.m[0][2] = 2 * (x * z + w * y);
        r.m[1][0] = 2 * (x * y + w * z);     r.m[1][1] = 1 - 2 * (x * x + z * z); r.m[1][2] = 2 * (y * z - w * x);
        r.m[2][0] = 2 * (x * z - w * y);     r.m[2][1] = 2 * (y * z + w * x);     r.m[2][2] = 1 - 2 * (x * x + y * y);
        return r;
    }
    static Quat from(const M3& m) {
        Quat q;
        float t = m.m[0][0] + m.m[1][1] + m.m[2][2];
        if (t > 0) {
            float s = std::sqrt(t + 1) * 2;
            q.w = 0.25f * s; q.x = (m.m[2][1] - m.m[1][2]) / s; q.y = (m.m[0][2] - m.m[2][0]) / s; q.z = (m.m[1][0] - m.m[0][1]) / s;
        } else if (m.m[0][0] > m.m[1][1] && m.m[0][0] > m.m[2][2]) {
            float s = std::sqrt(1 + m.m[0][0] - m.m[1][1] - m.m[2][2]) * 2;
            q.w = (m.m[2][1] - m.m[1][2]) / s; q.x = 0.25f * s; q.y = (m.m[0][1] + m.m[1][0]) / s; q.z = (m.m[0][2] + m.m[2][0]) / s;
        } else if (m.m[1][1] > m.m[2][2]) {
            float s = std::sqrt(1 + m.m[1][1] - m.m[0][0] - m.m[2][2]) * 2;
            q.w = (m.m[0][2] - m.m[2][0]) / s; q.x = (m.m[0][1] + m.m[1][0]) / s; q.y = 0.25f * s; q.z = (m.m[1][2] + m.m[2][1]) / s;
        } else {
            float s = std::sqrt(1 + m.m[2][2] - m.m[0][0] - m.m[1][1]) * 2;
            q.w = (m.m[1][0] - m.m[0][1]) / s; q.x = (m.m[0][2] + m.m[2][0]) / s; q.y = (m.m[1][2] + m.m[2][1]) / s; q.z = 0.25f * s;
        }
        q.normalize();
        return q;
    }
};

// ---------------------------------------------------------------- materials

// density kg/m3, friction, bounciness; by Material (scene.h order)
static const float DENSITY[12] = {950, 7800, 600, 2500, 2400, 1900, 2500, 300, 950, 920, 1500, 1600};
static const float FRICTION[12] = {0.5f, 0.45f, 0.6f, 0.75f, 0.8f, 0.75f, 0.35f, 0.9f, 0.5f, 0.05f, 0.7f, 0.8f};
static const float BOUNCE[12] = {0.35f, 0.2f, 0.3f, 0.1f, 0.1f, 0.1f, 0.25f, 0.05f, 0.35f, 0.1f, 0.05f, 0.0f};
// tires: grip and rolling resistance on each material (ice is slippery, sand and grass are soft)
static const float TIRE_GRIP[12] = {0.9f, 0.85f, 0.85f, 0.95f, 1.0f, 0.95f, 0.7f, 0.8f, 0.9f, 0.2f, 0.65f, 0.55f};
static const float TIRE_ROLL[12] = {0.015f, 0.015f, 0.02f, 0.015f, 0.012f, 0.015f, 0.015f, 0.04f, 0.015f, 0.01f, 0.08f, 0.16f};

static int matOf(const Entity& e) { return e.material >= 0 && e.material < 12 ? e.material : 0; }
float density(int material) { return DENSITY[material >= 0 && material < 12 ? material : 0]; }

static float volumeOf(const Entity& e) {
    vec3 mn, mx;
    e.localBounds(mn, mx);
    vec3 d = (mx - mn) * e.scale;
    float v = std::fabs(d.x * d.y * d.z);
    if (e.kind == Kind::Part) {
        if (e.shape == Shape::Sphere) v *= PI / 6;
        else if (e.shape == Shape::Cylinder) v *= PI / 4;
        else if (e.shape == Shape::Ramp) v *= 0.5f;
        else if (e.shape == Shape::Pyramid) v *= 1.0f / 3.0f;
    }
    return std::max(v, 0.001f);
}

float mass(const Entity& e) {
    if (e.vehicle) return e.veh.mass;
    return std::max(0.5f, volumeOf(e) * density(matOf(e)));
}

bool isDynamic(const Entity& e) {
    if (e.kind == Kind::Model) return !e.frozen || e.vehicle;
    return e.isGeometry() && !e.frozen && e.behavior == Behavior::None && !(e.kind == Kind::Part && e.shape == Shape::Spawn);
}

int rootOf(const Scene& s, const Entity& e) {
    int best = 0;
    for (const Entity* p = s.find(e.parent); p; p = s.find(p->parent))
        if (p->kind == Kind::Model && (!p->frozen || p->vehicle)) best = p->id;
    if (best) return best;
    if (e.kind == Kind::Model) return isDynamic(e) ? e.id : 0;
    return isDynamic(e) ? e.id : 0;
}

// ---------------------------------------------------------------- shapes

struct Hull {
    std::vector<vec3> v, samples;   // corners; corners + edge middles (contact points)
    struct Face { vec3 n; int vi; };
    std::vector<Face> faces;
};

static Hull makeHull(const std::vector<vec3>& v, const std::vector<std::pair<vec3, int>>& faces, const std::vector<std::pair<int, int>>& edges) {
    Hull h;
    h.v = v;
    h.samples = v;
    for (auto& e : edges) h.samples.push_back((v[e.first] + v[e.second]) * 0.5f);

    for (auto& f : faces) h.faces.push_back({normalize(f.first), f.second});
    return h;
}

static const Hull& hullCube() {
    static Hull h = [] {
        std::vector<vec3> v;
        for (int i = 0; i < 8; ++i) v.push_back({(i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f});
        std::vector<std::pair<vec3, int>> f = {{{1, 0, 0}, 1}, {{-1, 0, 0}, 0}, {{0, 1, 0}, 2}, {{0, -1, 0}, 0}, {{0, 0, 1}, 4}, {{0, 0, -1}, 0}};
        std::vector<std::pair<int, int>> e;
        for (int i = 0; i < 8; ++i) for (int b : {1, 2, 4}) if (!(i & b)) e.push_back({i, i | b});
        return makeHull(v, f, e);
    }();
    return h;
}

static const Hull& hullRamp() {   // rises towards -Z: the slope goes from (y -0.5, z +0.5) to (y +0.5, z -0.5)
    static Hull h = [] {
        std::vector<vec3> v = {{-0.5f, -0.5f, 0.5f}, {0.5f, -0.5f, 0.5f}, {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
                               {-0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}};
        std::vector<std::pair<vec3, int>> f = {{{0, -1, 0}, 0}, {{0, 0, -1}, 2}, {{1, 0, 0}, 1}, {{-1, 0, 0}, 0}, {{0, 1, 1}, 0}};
        std::vector<std::pair<int, int>> e = {{0, 1}, {2, 3}, {0, 2}, {1, 3}, {2, 4}, {3, 5}, {4, 5}, {0, 4}, {1, 5}};
        return makeHull(v, f, e);
    }();
    return h;
}

static const Hull& hullPyramid() {
    static Hull h = [] {
        std::vector<vec3> v = {{-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, 0.5f}, {-0.5f, -0.5f, 0.5f}, {0, 0.5f, 0}};
        std::vector<std::pair<vec3, int>> f = {{{0, -1, 0}, 0}, {{1, 0.5f, 0}, 1}, {{-1, 0.5f, 0}, 0}, {{0, 0.5f, 1}, 2}, {{0, 0.5f, -1}, 0}};
        std::vector<std::pair<int, int>> e = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {0, 4}, {1, 4}, {2, 4}, {3, 4}};
        return makeHull(v, f, e);
    }();
    return h;
}

static const Hull& hullCylinder() {   // axis Y, diameter 1, 12 sides
    static Hull h = [] {
        const int N = 12;
        std::vector<vec3> v;
        float r = 0.5f / std::cos(PI / N);
        for (int i = 0; i < N; ++i) {
            float a = (i + 0.5f) * 2 * PI / N;
            v.push_back({std::cos(a) * r, -0.5f, std::sin(a) * r});
        }
        for (int i = 0; i < N; ++i) { vec3 b = v[i]; v.push_back({b.x, 0.5f, b.z}); }
        std::vector<std::pair<vec3, int>> f = {{{0, -1, 0}, 0}, {{0, 1, 0}, N}};
        for (int i = 0; i < N; ++i) {
            float a = (i + 1) * 2 * PI / N;
            f.push_back({{std::cos(a), 0, std::sin(a)}, i});
        }
        std::vector<std::pair<int, int>> e;
        for (int i = 0; i < N; ++i) {
            e.push_back({i, (i + 1) % N});
            e.push_back({N + i, N + (i + 1) % N});
            e.push_back({i, N + i});
        }
        return makeHull(v, f, e);
    }();
    return h;
}

// a shape placed in the world for this step
struct WShape {
    int  entity = 0;
    int  body = -1;               // index into the bodies, -1 = static
    bool sphere = false, cube = false;
    const Hull* hull = nullptr;
    M3   M, Minv;                 // unit shape -> world (rotation and scale)
    vec3 t;                       // its center
    float radius = 0;             // spheres
    std::vector<vec3> pts;        // world samples (hulls): corners first, then edge middles
    size_t nCorners = 0;
    std::vector<vec3> pn;         // world face normals
    std::vector<float> pd;        // world plane distances
    AABB box;
    float friction = 0.5f, bounce = 0.2f;
    int material = 0;
};

static void buildShape(WShape& w) {
    if (w.sphere) {
        w.box = {w.t - vec3(w.radius, w.radius, w.radius), w.t + vec3(w.radius, w.radius, w.radius)};
        return;
    }
    const Hull& h = *w.hull;
    w.nCorners = h.v.size();
    w.pts.resize(h.samples.size());
    AABB b{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
    for (size_t i = 0; i < h.samples.size(); ++i) {
        vec3 p = w.M * h.samples[i] + w.t;
        w.pts[i] = p;
        b.min = {std::min(b.min.x, p.x), std::min(b.min.y, p.y), std::min(b.min.z, p.z)};
        b.max = {std::max(b.max.x, p.x), std::max(b.max.y, p.y), std::max(b.max.z, p.z)};
    }
    w.box = b;
    M3 nt = w.Minv.T();
    w.pn.resize(h.faces.size());
    w.pd.resize(h.faces.size());
    for (size_t i = 0; i < h.faces.size(); ++i) {
        vec3 n = normalize(nt * h.faces[i].n);
        w.pn[i] = n;
        w.pd[i] = dot(n, w.pts[h.faces[i].vi]);
    }
}

// the shape of a part: local (to its own center) linear map and center offset
static bool shapeOf(const Entity& e, const Hull*& hull, bool& sphere, bool& cube, vec3& centerLocal, vec3& size) {
    vec3 mn{-0.5f, -0.5f, -0.5f}, mx{0.5f, 0.5f, 0.5f};
    e.localBounds(mn, mx);
    centerLocal = (mn + mx) * 0.5f * e.scale;
    size = (mx - mn) * e.scale;
    sphere = cube = false;
    hull = &hullCube();
    if (e.kind == Kind::Part) {
        if (e.shape == Shape::Spawn) return false;
        if (e.shape == Shape::Sphere) {
            if (std::fabs(size.x - size.y) < 0.01f * size.x && std::fabs(size.x - size.z) < 0.01f * size.x) sphere = true;
            else hull = &hullCylinder();   // a stretched ball: close enough
        } else if (e.shape == Shape::Cylinder) hull = &hullCylinder();
        else if (e.shape == Shape::Ramp) hull = &hullRamp();
        else if (e.shape == Shape::Pyramid) hull = &hullPyramid();
        else cube = true;
    } else cube = true;
    return true;
}

static void placeShape(WShape& w, const Entity& e, const M3& R, const vec3& center) {
    const Hull* hull;
    bool sphere, cube;
    vec3 cl, size;
    shapeOf(e, hull, sphere, cube, cl, size);
    w.entity = e.id;
    w.sphere = sphere;
    w.cube = cube;
    w.hull = hull;
    w.material = matOf(e);
    w.friction = FRICTION[w.material];
    w.bounce = BOUNCE[w.material];
    w.t = center + R * cl;
    if (sphere) {
        w.radius = size.x * 0.5f;
    } else {
        w.M = R * diag(std::max(size.x, 0.01f), std::max(size.y, 0.01f), std::max(size.z, 0.01f));
        w.Minv = w.M.inverse();
    }
    buildShape(w);
}

// ---------------------------------------------------------------- bodies

struct Member {
    int  id;
    vec3 lp;          // position in the body frame
    M3   lR;          // rotation in the body frame
    bool collide;
    bool geometry;
};

struct Wheel {
    int   id = 0;            // the wheel part (0 = none, an invisible wheel)
    vec3  center;            // its center at rest, body frame
    M3    restR;             // its rotation at rest, body frame
    float radius = 0.35f;
    bool  front = false;
    int   side = 1;          // +1 right, -1 left
    // state
    float compress = 0, lastCompress = 0, spin = 0, suspLen = 0;
    bool  ground = false;
    vec3  contact, normal{0, 1, 0};
    float load = 0;
    int   surface = 0;
    bool  skid = false;
};

struct RBody {
    int   root = 0;
    vec3  x, v, w;
    Quat  q;
    float invMass = 0, massKg = 1;
    M3    invIl;             // inverse inertia, body frame
    std::vector<Member> members;
    vec3  pivotLocal;        // a Model's pivot in the body frame
    bool  asleep = false;
    float sleepTime = 0;
    vec3  lastPos, lastRot, lastVel;
    int   signature = 0;     // members: rebuilt when they change
    int   watchId = 0;       // a member, to notice when something else moved or turned the Model
    vec3  watchPos;
    M3    frame0;            // the body frame when it was built
    M3    modelRot0;         // the Model's Rotation when it was built (Model.Rotation follows the body)
    bool  touched = false;
    // vehicles
    bool  vehicle = false;
    std::vector<Wheel> wheels;
    float throttle = 0, brake = 0, steerIn = 0, steer = 0;
    bool  handbrake = false;
    int   gear = 1;
    float shiftTimer = 0;
    float inputTime = 0;
    VehicleState state;
    std::vector<int> shapes; // indices of its world shapes this step
};

// Source of a static collision shape, stored in the same order as the grid indices.
struct StaticPart {
    int id, material;
    Kind kind;
    Shape shape;
    vec3 pos, rot, scale;
    explicit StaticPart(const Entity& e) : id(e.id), material(e.material), kind(e.kind),
        shape(e.shape), pos(e.pos), rot(e.rot), scale(e.scale) {}
    bool matches(const Entity& e) const {
        auto same = [](vec3 a, vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
        // Mesh bounds can also change when the associated asset is replaced.
        return kind != Kind::MeshPart && id == e.id && kind == e.kind && shape == e.shape &&
               material == e.material && same(pos, e.pos) && same(rot, e.rot) && same(scale, e.scale);
    }
};

struct World {
    std::map<int, RBody> bodies;
    std::map<int, vec3> impulses;
    std::vector<WShape> shapes;      // the static ones first (kept while the static world doesn't change), then the bodies'
    const Scene* scene = nullptr;
    std::vector<StaticPart> staticParts;
    size_t staticCount = 0;
    // a grid over the static shapes, so a body only looks at what is near it
    std::unordered_map<long long, std::vector<int>> cells;
    std::vector<int> bigStatics;     // shapes too big for the grid (the ground)
    std::vector<unsigned> stamp;
    unsigned stampId = 0;
    struct Input { float t = 0, b = 0, s = 0; bool h = false; };
    std::map<int, Input> pendingInput;   // vehicle inputs set before the vehicle's first step
};
static World g;
static const float CELL = 8.0f;

static long long cellKey(int x, int y, int z) {
    return ((long long)(x & 0x1FFFFF) << 42) | ((long long)(y & 0x1FFFFF) << 21) | (long long)(z & 0x1FFFFF);
}

// Maintain ascending shape indices so contact order matches a full grid rebuild.
static void gridShape(int i, bool add) {
    auto update = [=](std::vector<int>& ids) {
        auto at = std::lower_bound(ids.begin(), ids.end(), i);
        if (add) ids.insert(at, i);
        else if (at != ids.end() && *at == i) ids.erase(at);
    };
    const AABB& b = g.shapes[i].box;
    int x0 = (int)std::floor(b.min.x / CELL), x1 = (int)std::floor(b.max.x / CELL);
    int y0 = (int)std::floor(b.min.y / CELL), y1 = (int)std::floor(b.max.y / CELL);
    int z0 = (int)std::floor(b.min.z / CELL), z1 = (int)std::floor(b.max.z / CELL);
    long long n = (long long)(x1 - x0 + 1) * (y1 - y0 + 1) * (z1 - z0 + 1);
    if (n > 64) { update(g.bigStatics); return; }
    for (int x = x0; x <= x1; ++x)
        for (int y = y0; y <= y1; ++y)
            for (int z = z0; z <= z1; ++z) {
                auto key = cellKey(x, y, z);
                auto& ids = g.cells[key];
                update(ids);
                if (ids.empty()) g.cells.erase(key);
            }
}

// every static shape whose cell touches the box (each once)
template <class F> static void forStaticsNear(const AABB& b, F&& f) {
    for (int i : g.bigStatics) f(i);
    int x0 = (int)std::floor(b.min.x / CELL), x1 = (int)std::floor(b.max.x / CELL);
    int y0 = (int)std::floor(b.min.y / CELL), y1 = (int)std::floor(b.max.y / CELL);
    int z0 = (int)std::floor(b.min.z / CELL), z1 = (int)std::floor(b.max.z / CELL);
    long long n = (long long)(x1 - x0 + 1) * (y1 - y0 + 1) * (z1 - z0 + 1);
    if (n > 512) {   // a huge box: just look at everything
        for (size_t i = 0; i < g.staticCount; ++i) {
            bool big = false;
            for (int k : g.bigStatics) if (k == (int)i) { big = true; break; }
            if (!big) f((int)i);
        }
        return;
    }
    if (++g.stampId == 0) { std::fill(g.stamp.begin(), g.stamp.end(), 0u); g.stampId = 1; }
    for (int x = x0; x <= x1; ++x)
        for (int y = y0; y <= y1; ++y)
            for (int z = z0; z <= z1; ++z) {
                auto it = g.cells.find(cellKey(x, y, z));
                if (it == g.cells.end()) continue;
                for (int i : it->second)
                    if (g.stamp[(size_t)i] != g.stampId) { g.stamp[(size_t)i] = g.stampId; f(i); }
            }
}

void reset() {
    g.bodies.clear();
    g.impulses.clear();
    g.shapes.clear();
    g.staticParts.clear();
    g.cells.clear();
    g.bigStatics.clear();
    g.stamp.clear();
    g.stampId = 0;
    g.staticCount = 0;
    g.pendingInput.clear();
}

void applyImpulse(const Scene& s, const Entity& e, const vec3& j) {
    int r = rootOf(s, e);
    if (!r) return;
    g.impulses[r] += j;
}

bool vehicleInput(int id, float& throttle, float& brake, float& steer, bool& handbrake) {
    auto it = g.bodies.find(id);
    if (it == g.bodies.end()) {
        auto pi = g.pendingInput.find(id);
        if (pi != g.pendingInput.end()) { throttle = pi->second.t; brake = pi->second.b; steer = pi->second.s; handbrake = pi->second.h; }
        else { throttle = brake = steer = 0; handbrake = false; }
        return false;
    }
    const RBody& b = it->second;
    throttle = b.throttle; brake = b.brake; steer = b.steerIn; handbrake = b.handbrake;
    return true;
}

void setVehicleInput(int id, float throttle, float brake, float steer, bool handbrake) {
    auto it = g.bodies.find(id);
    if (it == g.bodies.end()) {
        g.pendingInput[id] = {clampf(throttle, -1, 1), clampf(brake, 0, 1), clampf(steer, -1, 1), handbrake};
        return;
    }
    RBody& b = it->second;
    b.throttle = clampf(throttle, -1, 1);
    b.brake = clampf(brake, 0, 1);
    b.steerIn = clampf(steer, -1, 1);
    b.handbrake = handbrake;
    if (std::fabs(throttle) > 0.01f || brake > 0.01f || handbrake || std::fabs(steer) > 0.01f) {
        b.asleep = false;
        b.inputTime = 0;
    }
}

bool vehicleState(int id, VehicleState& out) {
    auto it = g.bodies.find(id);
    if (it == g.bodies.end() || !it->second.vehicle) return false;
    out = it->second.state;
    return true;
}

bool vehicleFrame(int id, vec3& pos, vec3& fwd, vec3& up, vec3& vel) {
    auto it = g.bodies.find(id);
    if (it == g.bodies.end()) return false;
    M3 R = it->second.q.matrix();
    pos = it->second.x;
    fwd = -R.col(2);
    up = R.col(1);
    vel = it->second.v;
    return true;
}

static bool isWheelName(const std::string& n) {
    std::string l;
    for (char c : n) l += (char)std::tolower((unsigned char)c);
    return l.find("wheel") != std::string::npos;
}

static void collectDescendants(const Scene& s, int id, std::vector<const Entity*>& out) {
    for (int child : s.childIds(id)) {
        const Entity& e = *s.find(child);
        out.push_back(&e);
        if (e.isGroup()) collectDescendants(s, child, out);
    }
}

static int signatureOf(const Scene& s, const Entity& root) {
    if (root.kind != Kind::Model) return root.id * 31 + (int)root.shape;
    std::vector<const Entity*> d;
    collectDescendants(s, root.id, d);
    int h = (int)d.size() * 7919;
    for (const Entity* e : d) h = h * 31 + e->id;
    return h;
}

// inertia of a part about its own center, in its own frame
static M3 partInertia(const Entity& e, float m) {
    const Hull* hull;
    bool sphere, cube;
    vec3 cl, sz;
    shapeOf(e, hull, sphere, cube, cl, sz);
    if (sphere) { float r = sz.x * 0.5f; float i = 0.4f * m * r * r; return diag(i, i, i); }
    return diag(m / 12 * (sz.y * sz.y + sz.z * sz.z), m / 12 * (sz.x * sz.x + sz.z * sz.z), m / 12 * (sz.x * sz.x + sz.y * sz.y));
}

static void buildBody(const Scene& s, const Entity& root, RBody& b) {
    vec3 keepV = b.v, keepW = b.w;
    b = RBody();
    b.root = root.id;
    b.v = keepV;
    b.w = keepW;
    b.signature = signatureOf(s, root);
    b.vehicle = root.vehicle;
    std::vector<const Entity*> parts;
    if (root.kind == Kind::Model) collectDescendants(s, root.id, parts);
    else parts.push_back(&root);

    // the frame: a single part's own rotation; a vehicle's body part; otherwise the world axes
    M3 R;
    const Entity* chassis = nullptr;
    if (root.kind != Kind::Model) R = fromEuler(root.rot);
    else if (root.vehicle) {
        float best = -1;
        for (const Entity* e : parts)
            if (e->isGeometry() && e->solid && !isWheelName(e->name) && volumeOf(*e) > best) { best = volumeOf(*e); chassis = e; }
        if (chassis) R = fromEuler(chassis->rot);
    }

    // center of mass
    float total = 0;
    vec3 com;
    for (const Entity* e : parts) {
        if (!e->isGeometry() || (root.vehicle && isWheelName(e->name))) continue;
        float m = mass(*e);
        total += m;
        com += e->pos * m;
    }
    if (total <= 0) {   // nothing heavy in it: its first object
        total = 1;
        com = parts.empty() ? root.pos : parts[0]->pos;
    } else com = com * (1.0f / total);
    float realMass = root.vehicle ? root.veh.mass : total;
    if (root.vehicle && chassis) com = com + R * root.veh.comOffset;
    b.x = com;
    b.q = Quat::from(R);
    b.frame0 = R;
    b.modelRot0 = fromEuler(root.rot);
    b.massKg = realMass;
    b.invMass = 1.0f / realMass;

    // members and inertia (scaled to the real mass for vehicles)
    M3 I = diag(0, 0, 0);
    float scale = realMass / total;
    M3 Rt = R.T();
    for (const Entity* e : parts) {
        if (!e->hasTransform()) continue;
        Member m;
        m.id = e->id;
        m.lp = Rt * (e->pos - b.x);
        m.lR = Rt * fromEuler(e->rot);
        m.geometry = e->isGeometry();
        bool wheel = root.vehicle && m.geometry && isWheelName(e->name);
        m.collide = m.geometry && e->solid && !wheel && !(e->kind == Kind::Part && e->shape == Shape::Spawn);
        if (wheel) {
            Wheel w;
            w.id = e->id;
            w.center = m.lp;
            w.restR = m.lR;
            vec3 mn, mx;
            e->localBounds(mn, mx);
            vec3 sz = (mx - mn) * e->scale;
            w.radius = std::max(0.1f, std::max(sz.x, sz.z) * 0.5f);
            b.wheels.push_back(w);
            continue;   // drawn by the vehicle, not a member
        }
        if (m.geometry) {
            float pm = mass(*e) * scale;
            M3 Ii = m.lR * partInertia(*e, pm) * m.lR.T();
            vec3 r = m.lp;
            float rr = dot(r, r);
            M3 pa = diag(rr, rr, rr);
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) pa.m[i][j] -= (&r.x)[i] * (&r.x)[j];
            I = I + Ii + pa.scaled(pm);
        }
        b.members.push_back(m);
    }
    if (root.kind == Kind::Model) b.pivotLocal = Rt * (root.pos - b.x);
    // keep the inertia from being tiny (thin parts spin wildly otherwise)
    float minI = realMass * 0.02f;
    for (int i = 0; i < 3; ++i) I.m[i][i] = std::max(I.m[i][i], minI);
    if (root.vehicle) I = I.scaled(1.3f);   // cars feel heavier to turn
    b.invIl = I.inverse();

    if (root.vehicle) {
        // no wheel parts: four invisible wheels under the corners of the body
        if (b.wheels.empty() && chassis) {
            vec3 mn, mx;
            chassis->localBounds(mn, mx);
            vec3 sz = (mx - mn) * chassis->scale;
            vec3 c = Rt * (chassis->pos - b.x);
            for (int i = 0; i < 4; ++i) {
                Wheel w;
                w.radius = 0.35f;
                w.center = c + vec3((i & 1) ? sz.x * 0.42f : -sz.x * 0.42f, -sz.y * 0.5f, (i & 2) ? sz.z * 0.35f : -sz.z * 0.35f);
                b.wheels.push_back(w);
            }
        }
        for (Wheel& w : b.wheels) {
            w.front = w.center.z < 0;   // the front is -Z
            w.side = w.center.x >= 0 ? 1 : -1;
        }
    }
    b.lastPos = root.kind == Kind::Model ? root.pos : root.pos;
    b.lastRot = root.rot;
    b.lastVel = root.vel;
}

static M3 worldInvInertia(const RBody& b, const M3& R) { return R * b.invIl * R.T(); }

// ---------------------------------------------------------------- contacts

struct Contact {
    int a = -1, b = -1;        // body indices (b = -1: static)
    vec3 p, n;                 // point, normal (pushes a away from b)
    float depth = 0, friction = 0.5f, bounce = 0;
    // solver
    vec3 ra, rb, t1, t2;
    float mN = 0, mT1 = 0, mT2 = 0, bias = 0, accN = 0, accT1 = 0, accT2 = 0, vBounce = 0;
};

// is point p inside hull shape h? returns the depth and the face normal
static bool pointInHull(const WShape& h, const vec3& p, float& depth, vec3& n) {
    float best = -1e9f;
    int bi = -1;
    for (size_t i = 0; i < h.pn.size(); ++i) {
        float d = dot(h.pn[i], p) - h.pd[i];
        if (d > 0.002f) return false;
        if (d > best) { best = d; bi = (int)i; }
    }
    if (bi < 0) return false;
    depth = -best;
    n = h.pn[bi];
    return true;
}

static void addContact(std::vector<Contact>& out, int a, int b, const vec3& p, const vec3& n, float depth, const WShape& sa, const WShape& sb) {
    Contact c;
    c.a = a;
    c.b = b;
    c.p = p;
    c.n = n;
    c.depth = depth;
    c.friction = std::sqrt(sa.friction * sb.friction);
    c.bounce = std::max(sa.bounce, sb.bounce);
    out.push_back(c);
}

static void sphereHull(const WShape& sp, const WShape& h, vec3& n, float& depth, vec3& p, bool& hit) {
    hit = false;
    float best = -1e9f;
    int bi = -1;
    for (size_t i = 0; i < h.pn.size(); ++i) {
        float d = dot(h.pn[i], sp.t) - h.pd[i];
        if (d > best) { best = d; bi = (int)i; }
    }
    if (bi < 0 || best > sp.radius) return;
    if (h.cube) {
        // the exact closest point of a box
        vec3 l = h.Minv * (sp.t - h.t);
        vec3 c{clampf(l.x, -0.5f, 0.5f), clampf(l.y, -0.5f, 0.5f), clampf(l.z, -0.5f, 0.5f)};
        vec3 q = h.M * c + h.t;
        vec3 d = sp.t - q;
        float dist = length(d);
        if (best > 0) {
            if (dist >= sp.radius || dist < 1e-6f) return;
            n = d * (1.0f / dist);
            depth = sp.radius - dist;
            p = q;
            hit = true;
            return;
        }
    }
    n = h.pn[bi];
    depth = sp.radius - best;
    p = sp.t - n * sp.radius;
    hit = true;
}

static void collide(std::vector<Contact>& out, int ia, int ib, const WShape& A, const WShape& B) {
    {
        const float e = 0.01f;
        if (A.box.min.x > B.box.max.x + e || A.box.max.x < B.box.min.x - e || A.box.min.y > B.box.max.y + e ||
            A.box.max.y < B.box.min.y - e || A.box.min.z > B.box.max.z + e || A.box.max.z < B.box.min.z - e)
            return;
    }
    size_t start = out.size();
    if (A.sphere && B.sphere) {
        vec3 d = A.t - B.t;
        float dist = length(d), r = A.radius + B.radius;
        if (dist >= r || dist < 1e-6f) return;
        vec3 n = d * (1.0f / dist);
        addContact(out, ia, ib, B.t + n * B.radius, n, r - dist, A, B);
        return;
    }
    if (A.sphere || B.sphere) {
        const WShape& sp = A.sphere ? A : B;
        const WShape& h = A.sphere ? B : A;
        vec3 n, p;
        float depth;
        bool hit;
        sphereHull(sp, h, n, depth, p, hit);
        if (!hit) return;
        if (A.sphere) addContact(out, ia, ib, p, n, depth, A, B);
        else addContact(out, ia, ib, p, -n, depth, A, B);
        return;
    }
    // the separating axis with the least overlap (faces of both) is the contact normal
    float bestOverlap = 1e9f;
    vec3 n;
    float topB = 0, botA = 0;
    auto test = [&](const vec3& axis) {
        float minA = 1e9f, maxA = -1e9f, minB = 1e9f, maxB = -1e9f;
        for (size_t i = 0; i < A.nCorners; ++i) { float d = dot(axis, A.pts[i]); minA = std::min(minA, d); maxA = std::max(maxA, d); }
        for (size_t i = 0; i < B.nCorners; ++i) { float d = dot(axis, B.pts[i]); minB = std::min(minB, d); maxB = std::max(maxB, d); }
        float overlap = std::min(maxA, maxB) - std::max(minA, minB);
        if (overlap < 0) return false;   // separated
        if (overlap < bestOverlap) {
            bestOverlap = overlap;
            // point it from B to A
            bool flip = (minA + maxA) < (minB + maxB);
            n = flip ? -axis : axis;
            topB = flip ? -minB : maxB;      // B's surface along n
            botA = flip ? -maxA : minA;      // A's surface along n
        }
        return true;
    };
    for (const vec3& ax : A.pn) if (!test(ax)) return;
    for (const vec3& ax : B.pn) if (!test(ax)) return;
    auto near = [](const AABB& b, const vec3& p) {
        const float e = 0.01f;
        return p.x >= b.min.x - e && p.x <= b.max.x + e && p.y >= b.min.y - e && p.y <= b.max.y + e && p.z >= b.min.z - e && p.z <= b.max.z + e;
    };
    float depth;
    vec3 fn;
    for (const vec3& p : A.pts)
        if (near(B.box, p) && pointInHull(B, p, depth, fn)) addContact(out, ia, ib, p, n, std::max(0.0f, topB - dot(n, p)), A, B);
    for (const vec3& p : B.pts)
        if (near(A.box, p) && pointInHull(A, p, depth, fn)) addContact(out, ia, ib, p, n, std::max(0.0f, dot(n, p) - botA), A, B);
    // keep the deepest 8
    size_t count = out.size() - start;
    if (count > 8) {
        std::sort(out.begin() + start, out.end(), [](const Contact& x, const Contact& y) { return x.depth > y.depth; });
        out.resize(start + 8);
    }
}

// ---------------------------------------------------------------- rays

static float rayShape(const WShape& s, const vec3& o, const vec3& d, float maxDist, vec3& nOut) {
    if (s.sphere) {
        vec3 m = o - s.t;
        float b = dot(m, d), c = dot(m, m) - s.radius * s.radius;
        if (c > 0 && b > 0) return -1;
        float disc = b * b - c;
        if (disc < 0) return -1;
        float t = -b - std::sqrt(disc);
        if (t < 0 || t > maxDist) return -1;
        nOut = normalize(o + d * t - s.t);
        return t;
    }
    float tin = 0, tout = maxDist;
    vec3 nin;
    bool entered = false;
    for (size_t i = 0; i < s.pn.size(); ++i) {
        float denom = dot(s.pn[i], d), dist = dot(s.pn[i], o) - s.pd[i];
        if (std::fabs(denom) < 1e-8f) {
            if (dist > 0) return -1;
            continue;
        }
        float t = -dist / denom;
        if (denom < 0) {
            if (t > tin) { tin = t; nin = s.pn[i]; entered = true; }
        } else if (t < tout) tout = t;
        if (tin > tout) return -1;
    }
    if (!entered) return -1;   // the ray starts inside
    nOut = nin;
    return tin;
}

static float rayWorld(const vec3& o, const vec3& d, float maxDist, int ignoreBody, vec3& n, int& material, int& hitBody) {
    float best = -1;
    auto test = [&](const WShape& s) {
        // a quick test against its box (slabs)
        float t0 = 0, t1 = best < 0 ? maxDist : best;
        bool miss = false;
        for (int ax = 0; ax < 3 && !miss; ++ax) {
            float oa = (&o.x)[ax], da = (&d.x)[ax], mn = (&s.box.min.x)[ax] - 0.01f, mx = (&s.box.max.x)[ax] + 0.01f;
            if (std::fabs(da) < 1e-8f) { if (oa < mn || oa > mx) miss = true; continue; }
            float a1 = (mn - oa) / da, a2 = (mx - oa) / da;
            if (a1 > a2) std::swap(a1, a2);
            t0 = std::max(t0, a1);
            t1 = std::min(t1, a2);
            if (t0 > t1) miss = true;
        }
        if (miss) return;
        vec3 nn;
        float t = rayShape(s, o, d, best < 0 ? maxDist : best, nn);
        if (t >= 0 && (best < 0 || t < best)) {
            best = t;
            n = nn;
            material = s.material;
            hitBody = s.body;
        }
    };
    vec3 e = o + d * maxDist;
    AABB rb{{std::min(o.x, e.x), std::min(o.y, e.y), std::min(o.z, e.z)}, {std::max(o.x, e.x), std::max(o.y, e.y), std::max(o.z, e.z)}};
    forStaticsNear(rb, [&](int i) { test(g.shapes[(size_t)i]); });
    for (size_t i = g.staticCount; i < g.shapes.size(); ++i) {
        const WShape& s = g.shapes[i];
        if (s.body >= 0 && s.body == ignoreBody) continue;
        test(s);
    }
    return best;
}

// ---------------------------------------------------------------- the step

static std::vector<RBody*> order;   // bodies by index this step

static void applyImpulseAt(RBody& b, const M3& Iw, const vec3& j, const vec3& r) {
    b.v += j * b.invMass;
    b.w += Iw * cross(r, j);
}

// wheels: springs, dampers and tires
static void vehicleForces(RBody& b, int bi, float dt, float gScene) {
    M3 R = b.q.matrix();
    M3 Iw = worldInvInertia(b, R);
    vec3 up = R.col(1), right = R.col(0), fwdC = -R.col(2);
    const Entity* root = g.scene->find(b.root);
    if (!root) return;
    const Entity::VehicleCfg& cfg = root->veh;
    bool sim = cfg.mode == 1;
    float m = b.massKg;
    int nW = std::max(1, (int)b.wheels.size());
    float G = 9.81f;
    float gripNorm = G / std::max(gScene, 0.1f);   // grip in "G" stays the same with any Workspace gravity
    float speedF = dot(b.v, fwdC);
    float speedAbs = length(b.v);
    float vTop = std::max(cfg.topSpeed, 10.0f) / 3.6f;

    // steering: slower at speed (more with the assisted model)
    float lock = cfg.steerLock * (sim ? lerpf(1, 0.7f, clampf(speedAbs / 45, 0, 1)) : lerpf(1, 0.35f, clampf(speedAbs / 40, 0, 1)));
    float target = b.steerIn * lock;
    float rate = (sim ? 120.0f : 160.0f) * dt;
    b.steer += clampf(target - b.steer, -rate, rate);

    // the engine and the gearbox (automatic)
    int gears = std::max(1, std::min(8, cfg.gears));
    auto ratio = [&](int i) { return gears == 1 ? 1.0f : 3.33f * std::pow(0.9f / 3.33f, (float)i / (gears - 1)); };
    auto gearTop = [&](int i) { return vTop * (gears == 1 ? 1.0f : 0.9f / ratio(i)); };
    float drive = 0;
    float braking = b.brake;
    float throttle = b.throttle;
    if (throttle < -0.01f && speedF > 1.0f) { braking = std::max(braking, -throttle); throttle = 0; }   // S while going forward: brake
    if (throttle > 0.01f && speedF < -1.0f) { braking = std::max(braking, throttle); throttle = 0; }    // W while rolling back
    if (throttle < -0.01f) {
        b.gear = -1;
        if (-speedF < 30 / 3.6f) drive = throttle * m * G * cfg.driveForce * 0.7f;
    } else {
        if (b.gear < 1) b.gear = 1;
        int gi = b.gear - 1;
        if (gi < gears - 1 && speedF > gearTop(gi) * 0.93f) { ++b.gear; b.shiftTimer = 0.18f; }
        else if (gi > 0 && speedF < gearTop(gi - 1) * 0.55f) { --b.gear; b.shiftTimer = 0.12f; }
        gi = b.gear - 1;
        float force = m * G * cfg.driveForce * (ratio(gi) / 3.33f);
        float limiter = clampf((gearTop(gi) * 1.02f - speedF) / (gearTop(gi) * 0.08f), 0, 1);   // the rev limiter
        if (b.shiftTimer > 0) { b.shiftTimer -= dt; force = 0; }
        drive = throttle * force * limiter;
        b.state.rpm = clampf(speedF / gearTop(gi), 0.12f, 1.0f) * (throttle > 0 ? 1.0f : 0.9f);
    }
    b.state.gear = b.gear;

    // air: drag sets the top speed (the last gear's pull = drag at top speed), downforce adds grip
    float dragK = m * G * cfg.driveForce * (ratio(gears - 1) / 3.33f) / (vTop * vTop);
    b.v -= b.v * (dragK * speedAbs * dt / m);
    float down = cfg.downforce * m * G * clampf(speedAbs / vTop, 0, 1.3f) * clampf(speedAbs / vTop, 0, 1.3f);

    // suspension
    float k = cfg.stiffness * (m * gScene / nW) / std::max(cfg.travel * 0.5f, 0.02f);
    float c = cfg.damping * 2.0f * std::sqrt(k * m / nW);
    int grounded = 0;
    for (Wheel& w : b.wheels) {
        vec3 hp = b.x + R * (w.center + vec3(0, cfg.travel * 0.5f, 0));
        vec3 n;
        int mat = 0, hitBody = -1;
        float t = rayWorld(hp, -up, cfg.travel + w.radius, bi, n, mat, hitBody);
        w.lastCompress = w.compress;
        if (t >= 0) {
            w.ground = true;
            w.suspLen = clampf(t - w.radius, 0, cfg.travel);
            w.compress = cfg.travel - w.suspLen;
            w.contact = hp - up * t;
            w.normal = n;
            w.surface = mat;
            ++grounded;
        } else {
            w.ground = false;
            w.suspLen = cfg.travel;
            w.compress = 0;
        }
    }
    // anti-roll bars: left and right wheels of an axle share their compression
    float arStiff = cfg.antiRoll * k;
    std::vector<float> extra(b.wheels.size(), 0.0f);
    for (size_t i = 0; i < b.wheels.size(); ++i)
        for (size_t j = i + 1; j < b.wheels.size(); ++j) {
            Wheel &a = b.wheels[i], &o = b.wheels[j];
            if (a.front != o.front || a.side == o.side) continue;
            float diff = a.compress - o.compress;
            extra[i] += arStiff * diff;
            extra[j] -= arStiff * diff;
        }

    float gripAssist = sim ? 0.95f : 1.15f;
    int driven = 0;
    for (const Wheel& w : b.wheels) if (w.ground && ((w.front && cfg.driveBias > 0.01f) || (!w.front && cfg.driveBias < 0.99f))) ++driven;
    float frontShare = 0, rearShare = 0;
    {
        int fr = 0, re = 0;
        for (const Wheel& w : b.wheels) if (w.ground) { if (w.front) ++fr; else ++re; }
        frontShare = fr ? cfg.driveBias / fr : 0;
        rearShare = re ? (1 - cfg.driveBias) / re : 0;
        if (!fr && re) rearShare = 1.0f / re;
        if (!re && fr) frontShare = 1.0f / fr;
    }
    bool anySkid = false;
    float wheelMass = m / std::max(1, grounded);
    for (size_t i = 0; i < b.wheels.size(); ++i) {
        Wheel& w = b.wheels[i];
        // the wheel turns with the road speed (or spins when the tire slips)
        vec3 wheelFwd = normalize(fwdC * std::cos(b.steer * DEG * (w.front ? 1.0f : 0.0f)) + right * std::sin(b.steer * DEG * (w.front ? 1.0f : 0.0f)));
        if (!w.ground) {
            w.spin += dot(b.v, wheelFwd) / w.radius * dt;
            continue;
        }
        vec3 r = w.contact - b.x;
        vec3 vp = b.v + cross(b.w, r);
        float compVel = (w.compress - w.lastCompress) / dt;
        float fs = k * w.compress + c * compVel + extra[i];
        if (w.compress >= cfg.travel - 0.001f) fs += k * 3 * std::max(0.0f, -dot(vp, w.normal)) * dt * 20;   // bump stop
        float load = std::max(0.0f, fs) + down / nW;
        w.load = load;
        applyImpulseAt(b, Iw, w.normal * (std::max(0.0f, fs) * dt), r);

        // the tire, in the plane of the road
        vec3 fw = normalize(wheelFwd - w.normal * dot(wheelFwd, w.normal));
        vec3 sw = normalize(cross(fw, w.normal));
        float vLong = dot(vp, fw), vLat = dot(vp, sw);
        float surf = TIRE_GRIP[w.surface] * gripAssist;
        float muMax = cfg.gripMax * surf * gripNorm, muMin = cfg.gripMin * surf * gripNorm;
        bool hb = b.handbrake && !w.front;
        if (hb) { muMax *= 0.45f; muMin *= 0.45f; }
        float alpha = std::atan2(std::fabs(vLat), std::max(std::fabs(vLong), 2.0f)) / DEG;
        float peak = std::max(cfg.slipAngle, 1.0f);
        float mu = alpha <= peak ? muMax * std::sin(std::min(alpha / peak, 1.0f) * PI * 0.5f)
                                 : lerpf(muMax, muMin, clampf((alpha - peak) / (peak * 2.0f), 0, 1));
        mu = std::max(mu, muMax * 0.12f);   // some grip even when rolling straight
        float fyCap = mu * load;
        float fyWant = -vLat * wheelMass / dt * 0.5f;
        float fy = clampf(fyWant, -fyCap, fyCap);

        // pulling, braking and rolling resistance
        float fx = drive * (w.front ? frontShare : rearShare);
        if (driven == 0) fx = 0;
        float brakeCap = cfg.brakeForce * m * G * (w.front ? cfg.brakeBias : 1 - cfg.brakeBias) / std::max(1, (int)b.wheels.size() / 2) * braking;
        if (hb) brakeCap += cfg.handbrake * m * G / std::max(1, (int)b.wheels.size() / 2);
        float stopForce = std::fabs(vLong) * wheelMass / dt;
        if (brakeCap > 0) fx -= (vLong > 0 ? 1.0f : -1.0f) * std::min(brakeCap, stopForce);
        float roll = TIRE_ROLL[w.surface] * load;
        fx -= (vLong > 0 ? 1.0f : -1.0f) * std::min(roll, stopForce);

        // the friction circle: pulling and turning share the grip
        float cap = std::max(muMax * load, 1e-3f);
        float total = std::sqrt(fx * fx + fy * fy);
        w.skid = false;
        if (total > cap) {
            float s = (alpha > peak ? muMin * load : cap) / total;
            fx *= s;
            fy *= s;
            w.skid = true;
            anySkid = true;
        }
        if (alpha > peak * 1.3f && std::fabs(vLat) > 2.5f) { w.skid = true; anySkid = true; }
        // side forces act above the road (roll centre): less body roll than at the tire
        vec3 rLat = r + w.normal * (dot(b.x - w.contact, w.normal) * clampf(cfg.rollCentre, 0, 1));
        applyImpulseAt(b, Iw, fw * (fx * dt), r);
        applyImpulseAt(b, Iw, sw * (fy * dt), rLat);
        float spinRate = vLong / w.radius;
        if (w.skid && drive != 0 && (w.front ? frontShare : rearShare) > 0) spinRate += 6.0f * (drive > 0 ? 1 : -1);
        if (hb || (brakeCap > 0 && w.skid)) spinRate = 0;
        w.spin += spinRate * dt;
    }
    // the assisted model: steadier when not sliding on purpose, and it rights itself after a roll
    if (!sim && grounded > 0 && !b.handbrake) {
        float yaw = dot(b.w, up);
        b.w -= up * (yaw * clampf(1.2f * dt, 0, 1) * (anySkid ? 0.5f : 0.25f));
    }
    // the assisted model keeps the car on its wheels: it damps rolling and leans back up from a big tilt
    if (!sim && grounded > 0) {
        float rollRate = dot(b.w, fwdC);
        b.w -= fwdC * (rollRate * clampf(1.2f * dt, 0, 1));
        float tilt = dot(right, vec3(0, 1, 0));   // > 0: leaning to the left
        if (std::fabs(tilt) > 0.3f) b.w += fwdC * ((tilt - (tilt > 0 ? 0.3f : -0.3f)) * 12.0f * dt);
    }
    if (grounded == 0 && speedAbs < 3 && up.y < 0.4f) {
        vec3 axis = cross(up, vec3(0, 1, 0));
        b.w += axis * (3.0f * dt);
    }
    b.state.speed = speedF * 3.6f;
    b.state.wheelsOnGround = grounded;
    b.state.steer = b.steer;
    b.state.skidding = anySkid;
    if (std::fabs(b.throttle) > 0.01f || b.brake > 0.01f || b.handbrake) b.inputTime = 0;
}

void step(Scene& s, float dt, const Body& player) {
    if (dt <= 0) return;
    g.scene = &s;
    float gScene = s.gravity;

    // --- bodies from the scene
    std::map<int, bool> wanted;
    for (const Entity& e : s.entities) {
        if (!e.live) continue;
        if (e.kind == Kind::Model) { if (isDynamic(e) && rootOf(s, e) == e.id) wanted[e.id] = true; }
        else if (isDynamic(e) && rootOf(s, e) == e.id) wanted[e.id] = true;
    }
    for (auto it = g.bodies.begin(); it != g.bodies.end();) {
        if (!wanted.count(it->first)) it = g.bodies.erase(it);
        else ++it;
    }
    for (auto& kv : wanted) {
        const Entity* e = s.find(kv.first);
        if (!e) continue;
        auto it = g.bodies.find(kv.first);
        if (it == g.bodies.end()) {
            RBody b;
            b.v = e->vel;
            buildBody(s, *e, b);
            auto pi = g.pendingInput.find(kv.first);   // a script drove it before it moved
            if (pi != g.pendingInput.end()) {
                b.throttle = pi->second.t; b.brake = pi->second.b; b.steerIn = pi->second.s; b.handbrake = pi->second.h;
                g.pendingInput.erase(pi);
            }
            g.bodies[kv.first] = b;
            continue;
        }
        RBody& b = it->second;
        // moved or changed by a script or the editor: start from where it is now
        bool moved = length(e->pos - b.lastPos) > 1e-4f || (e->kind != Kind::Model && length(e->rot - b.lastRot) > 1e-3f);
        const int signature = signatureOf(s, *e);
        bool teleported = false;
        if (e->kind == Kind::Model && b.watchId && b.signature == signature) {
            // a script moved or turned the parts (PivotTo, Rotation, or each part): the body follows them, keeping its shape
            const Entity* wm = s.find(b.watchId);
            const Member* mm = nullptr;
            for (const Member& m : b.members) if (m.id == b.watchId) { mm = &m; break; }
            if (wm && mm) {
                M3 R = b.q.matrix();
                M3 now = fromEuler(wm->rot), expect = R * mm->lR;
                float diff = 0;
                for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) diff = std::max(diff, std::fabs(now.m[i][j] - expect.m[i][j]));
                bool turned = diff > 2e-3f;
                if (turned || length(wm->pos - b.watchPos) > 1e-4f) {
                    M3 Rn = turned ? now * mm->lR.T() : R;
                    b.q = Quat::from(Rn);
                    b.x = wm->pos - Rn * mm->lp;
                    if (turned) b.w = vec3();
                    for (Wheel& w : b.wheels) w.compress = w.lastCompress = 0;
                    b.asleep = false;
                    b.sleepTime = 0;
                    teleported = true;
                }
            }
        }
        if (!teleported && e->kind == Kind::Model) {
            // a script set the Velocity of one part: the whole Model gets it
            M3 R = b.q.matrix();
            for (const Member& m : b.members) {
                if (!m.geometry) continue;
                const Entity* me = s.find(m.id);
                if (!me || (b.vehicle && isWheelName(me->name))) continue;   // wheels are moved by the suspension
                vec3 expect = b.v + cross(b.w, R * m.lp);
                if (length(me->vel - expect) > 1e-3f) {
                    b.v = me->vel - cross(b.w, R * m.lp);
                    b.asleep = false;
                    b.sleepTime = 0;
                    break;
                }
            }
        }
        if (b.signature != signature || (moved && e->kind != Kind::Model)) {
            vec3 v = b.v, w = b.w;
            bool veh = b.vehicle;
            std::vector<Wheel> wheels = b.wheels;
            buildBody(s, *e, b);
            b.v = v;
            b.w = w;
            if (veh && b.vehicle && wheels.size() == b.wheels.size()) for (size_t i = 0; i < wheels.size(); ++i) b.wheels[i].spin = wheels[i].spin;
            b.asleep = false;
        } else if (moved && !teleported) {   // a Model moved by its pivot
            b.x += e->pos - b.lastPos;
            b.asleep = false;
        }
        if (length(e->vel - b.lastVel) > 1e-4f) { b.v = e->vel; b.asleep = false; }
    }

    // --- shapes: static (frozen, solid) and the bodies'
    order.clear();
    for (auto& kv : g.bodies) order.push_back(&kv.second);
    {
        // the static world is placed again only when it changed (moved, added, removed, frozen...)
        auto isStatic = [&](const Entity& e) {
            if (!e.live || !e.isGeometry() || !e.solid || e.collected) return false;
            if (e.kind == Kind::Part && e.shape == Shape::Spawn) return false;
            return rootOf(s, e) == 0;
        };
        g.shapes.resize(g.staticCount); // discard last step's dynamic shapes
        size_t count = 0;
        for (const Entity& e : s.entities) {
            if (!isStatic(e)) continue;
            const size_t i = count++;
            if (i < g.staticCount) {
                if (g.staticParts[i].matches(e)) continue;
                gridShape((int)i, false);
                g.staticParts[i] = StaticPart(e);
            } else {
                g.staticParts.emplace_back(e);
                g.shapes.emplace_back();
            }
            placeShape(g.shapes[i], e, fromEuler(e.rot), e.pos);
            gridShape((int)i, true);
        }
        for (size_t i = count; i < g.staticCount; ++i) {
            gridShape((int)i, false);
            g.staticParts.pop_back();
        }
        g.staticCount = count;
        g.shapes.resize(count);
        g.stamp.resize(count, 0);
    }
    for (size_t bi = 0; bi < order.size(); ++bi) {
        RBody& b = *order[bi];
        b.shapes.clear();
        M3 R = b.q.matrix();
        for (const Member& m : b.members) {
            if (!m.collide) continue;
            const Entity* e = s.find(m.id);
            if (!e) continue;
            WShape w;
            w.body = (int)bi;
            placeShape(w, *e, R * m.lR, b.x + R * m.lp);
            b.shapes.push_back((int)g.shapes.size());
            g.shapes.push_back(std::move(w));
        }
    }
    // the player is a box things land on
    if (player.exists) {
        WShape w;
        w.body = -1;
        w.cube = true;
        w.hull = &hullCube();
        vec3 sz = player.box.max - player.box.min;
        w.t = (player.box.min + player.box.max) * 0.5f;
        w.M = diag(sz.x, sz.y, sz.z);
        w.Minv = w.M.inverse();
        w.entity = -1;
        buildShape(w);
        g.shapes.push_back(std::move(w));
    }
    size_t playerShape = player.exists ? g.shapes.size() - 1 : (size_t)-1;

    // --- forces: gravity, pending impulses, vehicles
    for (size_t bi = 0; bi < order.size(); ++bi) {
        RBody& b = *order[bi];
        auto imp = g.impulses.find(b.root);
        if (imp != g.impulses.end()) {
            b.v += imp->second * b.invMass;
            b.asleep = false;
        }
        if (b.asleep) continue;
        b.v.y -= gScene * dt;
        if (b.vehicle) vehicleForces(b, (int)bi, dt, gScene);
    }
    g.impulses.clear();

    // --- the player pushes what it walks into (light things fly, heavy things barely move)
    if (player.exists) {
        vec3 hv{player.vel.x, 0, player.vel.z};
        float hs = length(hv);
        if (hs > 0.1f) {
            vec3 dir = hv * (1.0f / hs);
            AABB reach = player.box;
            reach.min += vec3(std::min(dir.x, 0.0f), 0.15f, std::min(dir.z, 0.0f)) * 0.25f;
            reach.max += vec3(std::max(dir.x, 0.0f), 0, std::max(dir.z, 0.0f)) * 0.25f;
            reach.min.y += 0.15f;
            vec3 pc = (player.box.min + player.box.max) * 0.5f;
            for (size_t bi = 0; bi < order.size(); ++bi) {
                RBody& b = *order[bi];
                for (int si : b.shapes) {
                    const WShape& sh = g.shapes[si];
                    if (!sh.box.overlaps(reach) || sh.box.min.y > player.box.max.y - 0.2f) continue;
                    vec3 p{clampf(pc.x + dir.x * 0.5f, sh.box.min.x, sh.box.max.x), clampf(pc.y, sh.box.min.y, sh.box.max.y),
                           clampf(pc.z + dir.z * 0.5f, sh.box.min.z, sh.box.max.z)};
                    M3 R = b.q.matrix();
                    M3 Iw = worldInvInertia(b, R);
                    vec3 r = p - b.x;
                    vec3 vpnt = b.v + cross(b.w, r);
                    float rel = hs - dot(vpnt, dir);
                    if (rel <= 0) break;
                    vec3 rn = cross(r, dir);
                    float kEff = b.invMass + dot(rn, Iw * rn);
                    float mEff = 1.0f / (1.0f / 80.0f + kEff);   // the player weighs 80 kg
                    applyImpulseAt(b, Iw, dir * (rel * mEff * 0.6f), r);
                    b.asleep = false;
                    break;
                }
            }
        }
    }

    // --- contacts
    std::vector<Contact> contacts;
    for (size_t bi = 0; bi < order.size(); ++bi) {
        RBody& b = *order[bi];
        b.touched = false;
        for (int si : b.shapes) {
            const WShape& A = g.shapes[si];
            AABB near{A.box.min - vec3(0.05f, 0.05f, 0.05f), A.box.max + vec3(0.05f, 0.05f, 0.05f)};
            forStaticsNear(near, [&](int k) { collide(contacts, (int)bi, -1, A, g.shapes[(size_t)k]); });
            if (playerShape != (size_t)-1) collide(contacts, (int)bi, -1, A, g.shapes[playerShape]);
            for (size_t bj = bi + 1; bj < order.size(); ++bj) {
                RBody& o = *order[bj];
                if (b.asleep && o.asleep) continue;
                for (int sj : o.shapes) collide(contacts, (int)bi, (int)bj, A, g.shapes[sj]);
            }
        }
    }
    for (const Contact& c : contacts) {
        order[c.a]->touched = true;
        if (c.b >= 0) {
            RBody &a = *order[c.a], &o = *order[c.b];
            // a moving body wakes a sleeping one it touches
            if (a.asleep != o.asleep) {
                RBody& awake = a.asleep ? o : a;
                if (length(awake.v) > 0.3f || length(awake.w) > 0.5f) { a.asleep = false; o.asleep = false; }
            }
            o.touched = true;
        }
    }
    // a sleeping body with nothing under it falls
    for (RBody* b : order) if (b->asleep && !b->touched) {
        b->asleep = false;
        b->sleepTime = 0; // gravity resumes next step; do not immediately sleep again
    }

    // --- solve
    // sleeping bodies hold still like the ground for the ones that touch them
    std::vector<M3> Iws(order.size()), Rs(order.size());
    std::vector<float> invM(order.size());
    for (size_t i = 0; i < order.size(); ++i) {
        Rs[i] = order[i]->q.matrix();
        bool still = order[i]->asleep;
        Iws[i] = still ? diag(0, 0, 0) : worldInvInertia(*order[i], Rs[i]);
        invM[i] = still ? 0 : order[i]->invMass;
    }
    auto kick = [&](int i, const vec3& j, const vec3& r) {
        if (order[i]->asleep) return;
        order[i]->v += j * invM[i];
        order[i]->w += Iws[i] * cross(r, j);
    };
    for (Contact& c : contacts) {
        RBody& a = *order[c.a];
        RBody* o = c.b >= 0 ? order[c.b] : nullptr;
        if (a.asleep && (!o || o->asleep)) continue;
        c.ra = c.p - a.x;
        c.rb = o ? c.p - o->x : vec3();
        vec3 rna = cross(c.ra, c.n), rnb = cross(c.rb, c.n);
        float kN = invM[c.a] + dot(rna, Iws[c.a] * rna);
        if (o) kN += invM[c.b] + dot(rnb, Iws[c.b] * rnb);
        c.mN = kN > 0 ? 1.0f / kN : 0;
        vec3 t1 = std::fabs(c.n.x) > 0.57f ? vec3(c.n.y, -c.n.x, 0) : vec3(0, c.n.z, -c.n.y);
        c.t1 = normalize(t1);
        c.t2 = cross(c.n, c.t1);
        auto tm = [&](const vec3& t) {
            vec3 x1 = cross(c.ra, t), x2 = cross(c.rb, t);
            float kk = invM[c.a] + dot(x1, Iws[c.a] * x1);
            if (o) kk += invM[c.b] + dot(x2, Iws[c.b] * x2);
            return kk > 0 ? 1.0f / kk : 0.0f;
        };
        c.mT1 = tm(c.t1);
        c.mT2 = tm(c.t2);
        c.bias = 0.2f / dt * std::max(0.0f, c.depth - 0.005f);
        c.bias = std::min(c.bias, 4.0f);
        vec3 dv = a.v + cross(a.w, c.ra) - (o ? o->v + cross(o->w, c.rb) : vec3());
        float vn = dot(dv, c.n);
        c.vBounce = vn < -1.5f ? -c.bounce * vn : 0;
    }
    for (int it = 0; it < 12; ++it) {
        for (Contact& c : contacts) {
            if (c.mN == 0) continue;
            RBody& a = *order[c.a];
            RBody* o = c.b >= 0 ? order[c.b] : nullptr;
            if (a.asleep && (!o || o->asleep)) continue;
            auto rel = [&]() { return a.v + cross(a.w, c.ra) - (o ? o->v + cross(o->w, c.rb) : vec3()); };
            auto push = [&](const vec3& j) {
                kick(c.a, j, c.ra);
                if (o) kick(c.b, -j, c.rb);
            };
            // normal
            float vn = dot(rel(), c.n);
            float dl = c.mN * (-vn + std::max(c.bias, c.vBounce));
            float old = c.accN;
            c.accN = std::max(0.0f, old + dl);
            push(c.n * (c.accN - old));
            // friction
            float lim = c.friction * c.accN;
            vec3 dv = rel();
            float d1 = -c.mT1 * dot(dv, c.t1), o1 = c.accT1;
            c.accT1 = clampf(o1 + d1, -lim, lim);
            float d2 = -c.mT2 * dot(dv, c.t2), o2 = c.accT2;
            c.accT2 = clampf(o2 + d2, -lim, lim);
            push(c.t1 * (c.accT1 - o1) + c.t2 * (c.accT2 - o2));
        }
    }

    // --- move
    for (RBody* bp : order) {
        RBody& b = *bp;
        if (b.asleep) continue;
        // a little air resistance, more for spinning
        b.v *= std::exp(-0.02f * dt);
        b.w *= std::exp(-0.08f * dt);
        float maxV = 120;
        if (length(b.v) > maxV) b.v = normalize(b.v) * maxV;
        if (length(b.w) > 40) b.w = normalize(b.w) * 40;
        b.x += b.v * dt;
        Quat wq{0, b.w.x, b.w.y, b.w.z};
        Quat dq = wq * b.q;
        b.q.w += 0.5f * dq.w * dt; b.q.x += 0.5f * dq.x * dt; b.q.y += 0.5f * dq.y * dt; b.q.z += 0.5f * dq.z * dt;
        b.q.normalize();
        // sleeping: resting long enough
        b.inputTime += dt;
        bool driving = b.vehicle && b.inputTime < 0.5f;
        if (!driving && length(b.v) < 0.08f && length(b.w) < 0.12f) {
            b.sleepTime += dt;
            if (b.sleepTime > 0.6f) { b.asleep = true; b.v = vec3(); b.w = vec3(); }
        } else b.sleepTime = 0;
    }

    // --- back into the scene
    for (RBody* bp : order) {
        RBody& b = *bp;
        Entity* root = s.find(b.root);
        if (!root) continue;
        M3 R = b.q.matrix();
        for (const Member& m : b.members) {
            Entity* e = s.find(m.id);
            if (!e) continue;
            e->pos = b.x + R * m.lp;
            e->rot = toEuler(R * m.lR);
            e->vel = b.v + cross(b.w, R * m.lp);
            e->angVel = b.w;
            e->asleep = b.asleep;
        }
        if (b.vehicle) {
            const Entity::VehicleCfg& cfg = root->veh;
            for (Wheel& w : b.wheels) {
                if (!w.id) continue;
                Entity* e = s.find(w.id);
                if (!e) continue;
                vec3 c = w.center + vec3(0, cfg.travel * 0.5f - w.suspLen, 0);
                M3 steerR = rotY(w.front ? -b.steer * DEG : 0);
                M3 spinR = rotX(-w.spin);
                e->pos = b.x + R * c;
                e->rot = toEuler(R * steerR * spinR * w.restR);
                e->vel = b.v;
            }
        }
        if (root->kind == Kind::Model) {
            root->pos = b.x + R * b.pivotLocal;
            root->rot = toEuler(R * b.frame0.T() * b.modelRot0);
            b.watchId = 0;
            for (const Member& m : b.members) {
                if (!m.geometry) continue;
                const Entity* me = s.find(m.id);
                if (!me || (b.vehicle && isWheelName(me->name))) continue;   // not a wheel: they steer and spin
                b.watchId = m.id;
                b.watchPos = b.x + R * m.lp;
                break;
            }
        }
        root->vel = b.v;
        root->angVel = b.w;
        root->asleep = b.asleep;
        b.lastPos = root->pos;
        b.lastRot = root->rot;
        b.lastVel = root->vel;
        // fell out of the world
        if (b.x.y < -200) {
            root->frozen = true;
            root->vel = vec3();
        }
    }
}

float raycast(const Scene& s, const vec3& o, const vec3& d, float maxDist, vec3* normal, int ignoreRoot, int* hitId) {
    float best = -1;
    vec3 dn = normalize(d);
    for (const Entity& e : s.entities) {
        if (!e.live || !e.isGeometry() || !e.solid || e.collected) continue;
        if (e.kind == Kind::Part && e.shape == Shape::Spawn) continue;
        {
            // a quick test against its box first
            AABB b = e.bounds();
            float t0 = 0, t1 = best < 0 ? maxDist : best;
            bool miss = false;
            for (int ax = 0; ax < 3 && !miss; ++ax) {
                float oa = (&o.x)[ax], da = (&dn.x)[ax], mn = (&b.min.x)[ax] - 0.01f, mx = (&b.max.x)[ax] + 0.01f;
                if (std::fabs(da) < 1e-8f) { if (oa < mn || oa > mx) miss = true; continue; }
                float a1 = (mn - oa) / da, a2 = (mx - oa) / da;
                if (a1 > a2) std::swap(a1, a2);
                t0 = std::max(t0, a1);
                t1 = std::min(t1, a2);
                if (t0 > t1) miss = true;
            }
            if (miss) continue;
        }
        if (ignoreRoot && rootOf(s, e) == ignoreRoot) continue;
        WShape w;
        placeShape(w, e, fromEuler(e.rot), e.pos);
        vec3 n;
        float t = rayShape(w, o, dn, best < 0 ? maxDist : best, n);
        if (t >= 0 && (best < 0 || t < best)) {
            best = t;
            if (normal) *normal = n;
            if (hitId) *hitId = e.id;
        }
    }
    return best;
}

} // namespace physics
