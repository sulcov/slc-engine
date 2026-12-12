// SLC Engine - physics for parts that aren't Frozen
//
// Unfrozen parts fall with Workspace.Gravity, land on other objects, slide with friction,
// stack, and get pushed by the player. They keep their rotation (they don't tip over).
// Collisions use axis-aligned boxes, like the player's.
#pragma once
#include "scene.h"

namespace physics {

struct Body {           // the player, as seen by physics
    AABB box;
    vec3 vel;
    bool exists = false;
};

// Advances every unfrozen part in Workspace by dt seconds.
void step(Scene& scene, float dt, const Body& player);

// Is this part simulated? (unfrozen geometry in Workspace without an animated behavior)
bool isDynamic(const Entity& e);

// How heavy a part is (its volume in m^3, at least 0.05). Used for pushing and impulses.
float mass(const Entity& e);

} // namespace physics
