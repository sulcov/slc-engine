#include "physics.h"
#include <algorithm>
#include <cmath>

namespace physics {

static const float DEG = PI / 180.0f;
static const float SKIN = 0.002f;   // parts that rest on each other don't count as overlapping

bool isDynamic(const Entity& e) {
    if (e.frozen || !e.live || !e.isGeometry() || e.collected) return false;
    if (e.kind == Kind::Part && (e.shape == Shape::Spawn || e.shape == Shape::Ramp)) return false;
    return e.behavior == Behavior::None || e.behavior == Behavior::Lava || e.behavior == Behavior::Goal;
}

float mass(const Entity& e) {
    return std::max(0.05f, std::fabs(e.scale.x * e.scale.y * e.scale.z));
}

static AABB shrink(const AABB& b) {
    return {b.min + vec3(SKIN, SKIN, SKIN), b.max - vec3(SKIN, SKIN, SKIN)};
}

// surface of a ramp under the bottom-center of a box (ramps only rotate around Y)
static bool rampUnder(const Scene& s, const vec3& p, float& surfaceY) {
    bool found = false;
    for (const Entity& e : s.entities) {
        if (!e.live || e.kind != Kind::Part || e.shape != Shape::Ramp || !e.solid) continue;
        mat4 m = mat4::translate(e.pos) * mat4::rotateY(-e.rot.y * DEG) * mat4::scale(e.scale);
        vec3 l = m.inverse().transformPoint(p);
        if (std::fabs(l.x) > 0.5f || std::fabs(l.z) > 0.5f) continue;
        float y = e.pos.y + (-l.z) * e.scale.y;
        if (p.y > y - 0.6f && p.y < y + 0.02f) {
            if (!found || y > surfaceY) surfaceY = y;
            found = true;
        }
    }
    return found;
}

static bool blocked(const Scene& s, const Entity& e, const Body& player) {
    AABB b = shrink(e.bounds());
    if (s.collides(b, e.id)) return true;
    return player.exists && b.overlaps(player.box);
}

// moves along one axis; on a hit, finds the touching point and returns true
static bool moveAxis(Scene& s, Entity& e, int axis, float amount, const Body& player) {
    if (amount == 0) return false;
    float start = (&e.pos.x)[axis];
    (&e.pos.x)[axis] = start + amount;
    if (!blocked(s, e, player)) return false;
    // binary search for the furthest free position
    float lo = 0, hi = 1;
    for (int i = 0; i < 10; ++i) {
        float mid = (lo + hi) * 0.5f;
        (&e.pos.x)[axis] = start + amount * mid;
        if (blocked(s, e, player)) hi = mid; else lo = mid;
    }
    (&e.pos.x)[axis] = start + amount * lo;
    return true;
}

void step(Scene& s, float dt, const Body& player) {
    if (dt <= 0) return;
    for (Entity& e : s.entities) {
        if (!isDynamic(e)) continue;

        // the player pushes parts it walks into
        if (player.exists) {
            vec3 hv{player.vel.x, 0, player.vel.z};
            float hs = length(hv);
            if (hs > 0.1f) {
                vec3 dir = hv * (1.0f / hs);
                AABB reach = player.box;
                if (dir.x > 0) reach.max.x += 0.15f * dir.x + 0.01f; else reach.min.x += 0.15f * dir.x - 0.01f;
                if (dir.z > 0) reach.max.z += 0.15f * dir.z + 0.01f; else reach.min.z += 0.15f * dir.z - 0.01f;
                reach.min.y += 0.15f;  // not what the player stands on
                AABB b = e.bounds();
                if (b.overlaps(reach) && b.min.y < player.box.max.y - 0.2f) {
                    float push = hs * std::min(1.0f, 1.2f / mass(e));
                    vec3 want = dir * push;
                    if (std::fabs(want.x) > std::fabs(e.vel.x)) e.vel.x = want.x;
                    if (std::fabs(want.z) > std::fabs(e.vel.z)) e.vel.z = want.z;
                    e.asleep = false;
                }
            }
        }

        // a resting part wakes up when the support under it disappears or something pushes it
        if (e.asleep) {
            if (length(e.vel) > 0.01f) {
                e.asleep = false;
            } else {
                vec3 keep = e.pos;
                e.pos.y -= 0.02f;
                float ry;
                bool supported = blocked(s, e, player) || rampUnder(s, {e.pos.x, e.bounds().min.y + 0.02f, e.pos.z}, ry);
                e.pos = keep;
                if (supported) continue;
                e.asleep = false;
            }
        }

        e.vel.y -= s.gravity * dt;
        if (e.vel.y < -80) e.vel.y = -80;

        // small steps so fast parts don't pass through thin ones
        float maxSpeed = std::max(std::fabs(e.vel.x), std::max(std::fabs(e.vel.y), std::fabs(e.vel.z)));
        int n = std::max(1, std::min(16, (int)std::ceil(maxSpeed * dt / 0.2f)));
        float h = dt / n;
        bool grounded = false;
        for (int i = 0; i < n; ++i) {
            if (moveAxis(s, e, 1, e.vel.y * h, player)) {
                if (e.vel.y < 0) grounded = true;
                e.vel.y = e.vel.y < -6 ? -e.vel.y * 0.25f : 0;  // a small bounce on hard landings
            }
            // ramps: rest on the slope
            float ry;
            AABB b = e.bounds();
            if (e.vel.y <= 0 && rampUnder(s, {e.pos.x, b.min.y, e.pos.z}, ry) && b.min.y < ry) {
                e.pos.y += ry - b.min.y;
                e.vel.y = 0;
                grounded = true;
            }
            if (moveAxis(s, e, 0, e.vel.x * h, player)) e.vel.x = 0;
            if (moveAxis(s, e, 2, e.vel.z * h, player)) e.vel.z = 0;
        }
        // friction on the ground, a little air drag
        float k = grounded ? std::exp(-7.0f * dt) : std::exp(-0.1f * dt);
        e.vel.x *= k;
        e.vel.z *= k;
        if (grounded && std::fabs(e.vel.x) < 0.05f && std::fabs(e.vel.z) < 0.05f && std::fabs(e.vel.y) < 0.05f) {
            e.vel = {};
            e.asleep = true;
        }
        // fell out of the world: stop simulating it
        if (e.pos.y < -200) {
            e.vel = {};
            e.frozen = true;
        }
    }
}

} // namespace physics
