#include "vfx.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_map>

namespace vfx {

namespace {

struct Particle {
    vec3 pos, vel;
    float age = 0, life = 1;
    float seed = 0;   // per-particle variation (sizes, flicker)
};

struct Emitter {
    std::vector<Particle> parts;
    float carry = 0;          // fractional particles left over from the last frame
    bool started = false;     // the start burst was shot
    vec3 parentPos;           // where the part it sits in was last frame
    int parentId = 0;
};

std::unordered_map<int, Emitter> g_emitters;
std::mt19937 g_rng(12345);

float rnd(float a, float b) {
    if (b <= a) return a;
    return a + (b - a) * (float)(g_rng() % 100000) / 100000.0f;
}

vec3 perpendicular(const vec3& d) {
    vec3 a = std::fabs(d.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
    return normalize(cross(d, a));
}

// a random direction inside a cone of `spread` degrees around `dir`
vec3 coneDir(vec3 dir, float spread) {
    float len = length(dir);
    dir = len > 1e-5f ? dir * (1.0f / len) : vec3(0, 1, 0);
    float maxA = std::max(0.0f, std::min(180.0f, spread)) * PI / 180.0f;
    // uniform over the cap of the sphere
    float cosA = 1 - rnd(0, 1) * (1 - std::cos(maxA));
    float sinA = std::sqrt(std::max(0.0f, 1 - cosA * cosA));
    float phi = rnd(0, 2 * PI);
    vec3 u = perpendicular(dir), v = cross(dir, u);
    return dir * cosA + u * (std::cos(phi) * sinA) + v * (std::sin(phi) * sinA);
}

void spawn(const Entity& e, Emitter& em, int n) {
    for (int i = 0; i < n && (int)em.parts.size() < e.limit; ++i) {
        Particle p;
        p.pos = e.pos + vec3(rnd(-0.5f, 0.5f) * e.area.x, rnd(-0.5f, 0.5f) * e.area.y, rnd(-0.5f, 0.5f) * e.area.z);
        p.vel = coneDir(e.dir, e.spread) * rnd(e.speedMin, e.speedMax);
        p.life = std::max(0.05f, rnd(e.lifeMin, e.lifeMax));
        p.seed = rnd(0, 1);
        em.parts.push_back(p);
    }
}

const Entity* geometryParent(const Scene& s, const Entity& e) {
    const Entity* p = s.find(e.parent);
    return p && p->isGeometry() ? p : nullptr;
}

} // namespace

void update(Scene& s, float dt, bool follow) {
    if (dt <= 0) return;
    dt = std::min(dt, 0.1f);
    // forget emitters whose Effect is gone
    for (auto it = g_emitters.begin(); it != g_emitters.end();) {
        const Entity* e = s.find(it->first);
        if (!e || e->kind != Kind::Effect || !e->live) it = g_emitters.erase(it);
        else ++it;
    }
    for (Entity& e : s.entities) {
        if (e.kind != Kind::Effect || !e.live) continue;
        Emitter& em = g_emitters[e.id];
        // follow the part it is inside
        if (const Entity* par = follow ? geometryParent(s, e) : nullptr) {
            if (em.parentId == par->id) e.pos += par->pos - em.parentPos;
            em.parentId = par->id;
            em.parentPos = par->pos;
        } else {
            em.parentId = 0;
        }
        if (e.visible) {
            if (!em.started) {
                spawn(e, em, e.burst);
                em.started = true;
            }
            em.carry += std::max(0.0f, e.rate) * dt;
            int n = (int)em.carry;
            em.carry -= (float)n;
            spawn(e, em, n);
        }
        float g = -s.gravity * e.fxGravity;
        float dragK = std::exp(-std::max(0.0f, e.drag) * dt);
        for (Particle& p : em.parts) {
            p.age += dt;
            p.vel.y += g * dt;
            p.vel = p.vel * dragK;
            p.pos += p.vel * dt;
        }
        em.parts.erase(std::remove_if(em.parts.begin(), em.parts.end(), [](const Particle& p) { return p.age >= p.life; }),
                       em.parts.end());
    }
}

void emit(const Entity& e, int count) {
    if (e.kind != Kind::Effect) return;
    spawn(e, g_emitters[e.id], std::max(0, std::min(count, 5000)));
}

void clear(int id) {
    auto it = g_emitters.find(id);
    if (it != g_emitters.end()) it->second.parts.clear();
}

void clearAll() { g_emitters.clear(); }

void restart(Scene& s) {
    (void)s;
    g_emitters.clear();
}

int count(int id) {
    auto it = g_emitters.find(id);
    return it == g_emitters.end() ? 0 : (int)it->second.parts.size();
}

int total() {
    int n = 0;
    for (auto& kv : g_emitters) n += (int)kv.second.parts.size();
    return n;
}

void build(const Scene& s, const Camera& cam, std::vector<ParticleVert>& glow, std::vector<ParticleVert>& normal) {
    glow.clear();
    normal.clear();
    vec3 fwd = cam.forward();
    vec3 right = normalize(cross(fwd, vec3(0, 1, 0)));
    if (length(right) < 0.5f) right = vec3(1, 0, 0);
    vec3 up = cross(right, fwd);
    struct Item { float dist; size_t at; };
    std::vector<Item> order;
    std::vector<ParticleVert> tmp;
    for (const auto& kv : g_emitters) {
        const Entity* e = s.find(kv.first);
        if (!e || !e->live) continue;
        bool add = e->glow;
        std::vector<ParticleVert>& out = add ? glow : tmp;
        for (const Particle& p : kv.second.parts) {
            float t = std::min(1.0f, p.age / p.life);
            float size = e->sizeStart + (e->sizeEnd - e->sizeStart) * t;
            if (size <= 0.001f) continue;
            vec3 c = e->color + (e->colorEnd - e->color) * t;
            float a = e->alphaStart + (e->alphaEnd - e->alphaStart) * t;
            if (a <= 0.003f) continue;
            float look = (float)e->look;
            vec3 ax, ay;
            if (e->look == 2) {
                // spark: a streak along its movement
                vec3 v = p.vel;
                float sp = length(v);
                vec3 dirv = sp > 1e-4f ? v * (1.0f / sp) : up;
                vec3 toCam = normalize(cam.pos - p.pos);
                vec3 side = cross(dirv, toCam);
                float sl = length(side);
                side = sl > 1e-4f ? side * (1.0f / sl) : right;
                ax = side * (size * 0.5f);
                ay = dirv * (size * 0.5f + sp * 0.03f);
            } else {
                ax = right * (size * 0.5f);
                ay = up * (size * 0.5f);
            }
            size_t start = out.size();
            auto corner = [&](float sx, float sy, float u, float v) {
                vec3 q = p.pos + ax * sx + ay * sy;
                out.push_back({q, c.x, c.y, c.z, a, u, v, look});
            };
            corner(-1, -1, 0, 0); corner(1, -1, 1, 0); corner(1, 1, 1, 1);
            corner(-1, -1, 0, 0); corner(1, 1, 1, 1); corner(-1, 1, 0, 1);
            if (!add) order.push_back({dot(p.pos - cam.pos, fwd), start});
        }
    }
    // normal particles: far ones first
    std::sort(order.begin(), order.end(), [](const Item& a, const Item& b) { return a.dist > b.dist; });
    normal.reserve(tmp.size());
    for (const Item& it : order)
        for (size_t k = 0; k < 6; ++k) normal.push_back(tmp[it.at + k]);
}

void warm(Scene& s, float seconds) {
    for (float t = 0; t < seconds; t += 1.0f / 30.0f) update(s, 1.0f / 30.0f, false);
}

} // namespace vfx
