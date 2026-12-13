// SLC Engine - physics: rigid bodies and vehicles
//
// Unfrozen parts (and unfrozen Models, as one body) are rigid bodies: they fall with Workspace.Gravity,
// tumble, slide, bounce, stack and get pushed. Every shape collides as what it looks like: boxes,
// ramps, pyramids and cylinders as convex shapes, spheres as spheres. Mass comes from the size and the
// material (metal is heavy, wood is light), friction and bounciness from the materials that touch.
//
// The solver works like the ones in big engines (sequential impulses with friction, small fixed steps,
// sleeping bodies). Vehicles are a body with a ray per wheel: springs and dampers carry the car, and each
// tire has a grip curve over its slip angle and grip that grows with the load on it, so weight moves
// to the outside wheels in a corner and to the front when braking.
#pragma once
#include "scene.h"

namespace physics {

struct Body {           // the player, as seen by physics
    AABB box;
    vec3 vel;
    bool exists = false;
};

// Advances every unfrozen part and Model in Workspace by dt seconds (in small fixed steps).
void step(Scene& scene, float dt, const Body& player);

// Forgets every body (a new test, a new scene). Bodies are made again from the scene.
void reset();

// Is this object moved by physics as its own body? (unfrozen geometry, or an unfrozen Model / vehicle)
bool isDynamic(const Entity& e);
// The object whose body moves this one (itself, or the unfrozen Model it is in), or 0.
int  rootOf(const Scene& scene, const Entity& e);

// Mass in kg: the volume times the material's density (wood 600 kg/m3, metal 7800 ...).
float mass(const Entity& e);
float density(int material);

// An impulse (kg m/s) at the center of the object's body; applied at the next step.
void applyImpulse(const Scene& scene, const Entity& e, const vec3& impulse);

// Vehicles. Input: throttle and steer -1..1, brake 0..1.
struct VehicleState {
    float speed = 0;       // km/h, forward
    float rpm = 0;         // 0..1
    int   gear = 1;        // -1 reverse
    int   wheelsOnGround = 0;
    float steer = 0;       // the front wheels' angle, degrees
    bool  skidding = false;
};
void setVehicleInput(int id, float throttle, float brake, float steer, bool handbrake);
// what a vehicle is told to do right now (false: it isn't simulated yet)
bool vehicleInput(int id, float& throttle, float& brake, float& steer, bool& handbrake);
bool vehicleState(int id, VehicleState& out);
// Where the vehicle is and which way it faces (for the camera); false if it isn't simulated yet.
bool vehicleFrame(int id, vec3& pos, vec3& forward, vec3& up, vec3& vel);

// Ray against everything solid. Returns the distance, or -1. ignoreRoot: a body to skip.
float raycast(const Scene& scene, const vec3& origin, const vec3& dir, float maxDist, vec3* normal = nullptr,
              int ignoreRoot = 0, int* hitId = nullptr);

// Rotation helpers: the engine's Euler angles (degrees, Z then X then Y) <-> a rotation matrix (column-major 3x3).
void eulerToMatrix(const vec3& rotDeg, float m[9]);
vec3 matrixToEuler(const float m[9]);

} // namespace physics
