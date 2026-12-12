// SLC Engine - scene: objects, environment, saving and loading (.slc)
#pragma once
#include "kmath.h"
#include "renderer.h"
#include <string>
#include <vector>

enum class Shape { Cube, Sphere, Cylinder, Pyramid, Ramp, Spawn, Count };
enum class Behavior { None, Rotate, Bob, Collect, Lava, Goal, Count };

const char* shapeName(Shape s);        // display name for the UI
const char* behaviorName(Behavior b);

struct AABB {
    vec3 min, max;
    bool overlaps(const AABB& o) const {
        return min.x < o.max.x && max.x > o.min.x &&
               min.y < o.max.y && max.y > o.min.y &&
               min.z < o.max.z && max.z > o.min.z;
    }
};

struct Entity {
    int         id = 0;
    std::string name;
    Shape       shape = Shape::Cube;
    vec3        pos;
    vec3        rot;                  // degrees (X, Y, Z)
    vec3        scale{1, 1, 1};
    vec3        color{0.8f, 0.8f, 0.8f};
    bool        solid = true;         // the player collides with it
    bool        visible = true;
    float       checker = 0;          // checker: 0 = off, 1 = one-meter tiles
    bool        glow = false;         // glow
    Behavior    behavior = Behavior::None;

    // play-mode state (not saved)
    vec3  basePos;
    float baseRotY = 0;
    float time = 0;
    bool  collected = false;

    mat4 model() const;
    AABB bounds() const;   // axis-aligned bounds, also for rotated objects
};

struct Environment {
    int   preset = 0;        // 0 day, 1 sunset, 2 night, 3 fog
    float fog = 1.0f;        // fog density multiplier
};

Light makeLight(const Environment& env);
const char* environmentName(int preset);
constexpr int ENV_COUNT = 4;

class Scene {
public:
    std::vector<Entity> entities;
    Environment env;
    int nextId = 1;

    Entity& add(Shape shape);                 // new object with default settings
    Entity& addCopy(const Entity& e);         // copy with a new id and name
    int     indexOf(int id) const;
    Entity* find(int id);
    void    remove(int id);
    void    clear();
    void    makeDefault();                    // demo scene for the first launch

    std::string serialize() const;
    bool        deserialize(const std::string& text);
    bool        save(const std::string& path) const;
    bool        load(const std::string& path);

    // player collisions (solid, visible, uncollected objects except ramps and spawn)
    bool collides(const AABB& box) const;
    // mouse ray: returns the index of the nearest object or -1
    int  pick(const vec3& origin, const vec3& dir, float* outDist = nullptr) const;
    const Entity* spawn() const;

private:
    std::string uniqueName(const std::string& base) const;
};

bool rayBox(const vec3& o, const vec3& d, const vec3& bmin, const vec3& bmax, float& tHit);
