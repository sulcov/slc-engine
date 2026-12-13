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
    // how movement feels (m/s per second): speeding up, slowing down, turning around, steering in the air
    float groundAccel = 32.0f;
    float groundDecel = 26.0f;
    float turnAccel = 48.0f;
    float airAccel = 9.0f;
    float coyoteTime = 0.12f;      // a jump still works this long after walking off an edge
    float jumpBufferTime = 0.12f;  // a jump pressed this long before landing happens on landing
    float landDip = 0;             // how far the camera dips after a landing (goes back up by itself)
    int   groundMaterial = -1;     // the material under the feet (-1 = in the air)

    AABB boxAt(const vec3& p) const {
        return {{p.x - radius, p.y, p.z - radius}, {p.x + radius, p.y + height, p.z + radius}};
    }
    vec3 eye() const { return pos + vec3(0, eyeHeight - landDip, 0); }

    void update(const Scene& scene, const PlayerInput& in, float yaw, float dt);

private:
    float coyote = 0, jumpBuffer = 0;
    bool  jumpWasDown = false;
    bool moveAxis(const Scene& s, int axis, float amount);
    bool rampSurface(const Scene& s, const vec3& p, float& surfaceY) const;
};
