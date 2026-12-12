// SLC Engine - first-person player (walking, jumping, collisions, ramps, stairs)
#pragma once
#include "scene.h"

struct PlayerInput {
    float forward = 0, right = 0; // -1..1
    bool  jump = false, sprint = false, crouch = false;
};

class Player {
public:
    vec3  pos{0, 0, 0};   // feet position
    vec3  vel{0, 0, 0};
    float radius = 0.3f;
    float height = 1.75f;
    float eyeHeight = 1.62f;
    bool  onGround = false;
    vec3  wishVel;        // where the player wants to go (for pushing objects)

    float walkSpeed = 5.0f;
    float sprintSpeed = 8.5f;
    float crouchSpeed = 2.5f;
    float jumpSpeed = 7.0f;
    float gravity = 20.0f;
    float stepHeight = 0.55f;

    AABB boxAt(const vec3& p) const {
        return {{p.x - radius, p.y, p.z - radius}, {p.x + radius, p.y + height, p.z + radius}};
    }
    vec3 eye() const { return pos + vec3(0, eyeHeight, 0); }

    void update(const Scene& scene, const PlayerInput& in, float yaw, float dt);

private:
    bool moveAxis(const Scene& s, int axis, float amount);
    bool rampSurface(const Scene& s, const vec3& p, float& surfaceY) const;
};
