#include "player.h"

static const float DEG = PI / 180.0f;

bool Player::moveAxis(const Scene& s, int axis, float amount) {
    if (amount == 0.0f) return false;
    vec3 np = pos;
    (&np.x)[axis] += amount;
    if (!s.collides(boxAt(np))) { pos = np; return false; }
    // Resolve the contact against just the parts along this axis sweep. Nothing
    // in the scene moves between the ten bisection probes.
    AABB sweep = boxAt(pos);
    const AABB end = boxAt(np);
    if (amount < 0) (&sweep.min.x)[axis] = (&end.min.x)[axis];
    else (&sweep.max.x)[axis] = (&end.max.x)[axis];
    std::vector<AABB> candidates;
    for (const Entity& e : s.entities) {
        if (!e.live || !e.isGeometry() || !e.solid || e.collected) continue;
        if (e.kind == Kind::Part && (e.shape == Shape::Spawn || e.shape == Shape::Ramp)) continue;
        AABB bounds = e.bounds();
        if (bounds.overlaps(sweep)) candidates.push_back(bounds);
    }
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 10; ++i) {
        float mid = (lo + hi) * 0.5f;
        vec3 tp = pos;
        (&tp.x)[axis] += amount * mid;
        const AABB probe = boxAt(tp);
        bool hit = false;
        for (const AABB& b : candidates) if (b.overlaps(probe)) { hit = true; break; }
        if (hit) hi = mid; else lo = mid;
    }
    (&pos.x)[axis] += amount * lo;
    return true;
}

// ramp surface height under point p (ramps only rotate around Y)
bool Player::rampSurface(const Scene& s, const vec3& p, float& surfaceY) const {
    bool found = false;
    for (const Entity& e : s.entities) {
        if (!e.live || e.kind != Kind::Part || e.shape != Shape::Ramp || !e.solid) continue;
        mat4 m = mat4::translate(e.pos) * mat4::rotateY(-e.rot.y * DEG) * mat4::scale(e.scale);
        vec3 l = m.inverse().transformPoint(p);
        if (std::fabs(l.x) > 0.5f || std::fabs(l.z) > 0.5f) continue;
        float y = e.pos.y + (-l.z) * e.scale.y;  // local surface: y = -z
        if (p.y > y - 0.9f && p.y < y + 0.08f) {
            if (!found || y > surfaceY) surfaceY = y;
            found = true;
        }
    }
    return found;
}

void Player::update(const Scene& s, const PlayerInput& in, float yaw, float dt) {
    vec3 fwd{std::sin(yaw), 0, -std::cos(yaw)};
    vec3 rgt{std::cos(yaw), 0, std::sin(yaw)};
    vec3 wish = fwd * in.forward + rgt * in.right;
    if (length(wish) > 1.0f) wish = normalize(wish);

    // what the player stands on: ice is slippery, sand is slow
    float traction = 1.0f, surfaceSpeed = 1.0f;
    groundMaterial = -1;
    if (onGround) {
        if (int g = s.overlapping(boxAt(pos - vec3(0, 0.06f, 0)))) {
            if (const Entity* ge = s.find(g)) groundMaterial = ge->material;
        }
        if (groundMaterial == 9) traction = 0.12f;
        if (groundMaterial == 11) surfaceSpeed = 0.8f;
    }

    float speed = (in.crouch ? crouchSpeed : (in.sprint ? sprintSpeed : walkSpeed)) * surfaceSpeed;
    vec3 target = wish * speed;
    wishVel = target;

    // momentum: speed builds up and dies down instead of snapping to the target
    vec3 hv{vel.x, 0, vel.z};
    if (onGround) {
        bool turning = length(wish) > 0.1f && dot(hv, target) < 0;   // pushing against the way you go
        float rate = (length(wish) > 0.1f ? (turning ? turnAccel : groundAccel) : groundDecel) * traction;
        vec3 d = target - hv;
        float dl = length(d);
        if (dl > 1e-5f) hv = hv + d * (std::fmin(rate * dt, dl) / dl);
    } else {
        // in the air you can steer a little, and you keep the speed you jumped with
        float cap = std::fmax(length(hv), speed);
        if (length(wish) > 0.1f) {
            hv = hv + wish * (airAccel * dt);
            float l = length(hv);
            if (l > cap) hv = hv * (cap / l);
        }
    }
    vel.x = hv.x;
    vel.z = hv.z;

    // jumping: a short grace time after walking off an edge, and a press shortly before landing still counts
    bool pressed = in.jump && !jumpWasDown;
    jumpWasDown = in.jump;
    coyote = onGround ? coyoteTime : std::fmax(0.0f, coyote - dt);
    jumpBuffer = pressed ? jumpBufferTime : std::fmax(0.0f, jumpBuffer - dt);
    if (jumpBuffer > 0 && coyote > 0) {
        vel.y = jumpSpeed;
        onGround = false;
        coyote = jumpBuffer = 0;
    }
    vel.y -= gravity * dt;
    if (vel.y < -50.0f) vel.y = -50.0f;
    bool wasOnGround = onGround;
    float fallSpeed = -vel.y;

    for (int axis : {0, 2}) {
        float amount = (&vel.x)[axis] * dt;
        vec3 before = pos;
        bool blocked = moveAxis(s, axis, amount);
        if (blocked && onGround) {
            vec3 saved = pos;
            pos = before + vec3(0, stepHeight, 0);
            if (!s.collides(boxAt(pos))) {
                moveAxis(s, axis, amount);
                moveAxis(s, 1, -stepHeight);
                float gainStep = std::fabs((&pos.x)[axis] - (&before.x)[axis]);
                float gainFlat = std::fabs((&saved.x)[axis] - (&before.x)[axis]);
                if (gainStep <= gainFlat + 1e-4f) pos = saved;
            } else {
                pos = saved;
            }
            blocked = (pos.x == saved.x && pos.y == saved.y && pos.z == saved.z);
        }
        if (blocked) (&vel.x)[axis] = 0;
    }

    bool hit = moveAxis(s, 1, vel.y * dt);
    if (hit) {
        if (vel.y < 0) onGround = true;
        vel.y = 0;
    } else {
        onGround = s.collides(boxAt(pos - vec3(0, 0.02f, 0))) && vel.y <= 0;
    }

    // ramps: when standing on a slope, stick to its surface
    float ry;
    if (vel.y <= 0 && rampSurface(s, pos, ry)) {
        vec3 np{pos.x, ry, pos.z};
        if (!s.collides(boxAt(np))) {
            pos = np;
            vel.y = 0;
            onGround = true;
        }
    }

    // landing: the camera dips a little, more after a long fall
    if (onGround && !wasOnGround && fallSpeed > 4.0f) landDip = std::fmin(0.35f, (fallSpeed - 4.0f) * 0.03f + 0.06f);
    landDip = std::fmax(0.0f, landDip - dt * 1.2f);
}
