// SLC Engine - scena: objekty, prostredi, ukladani a nacitani (.slc)
#pragma once
#include "kmath.h"
#include "renderer.h"
#include <string>
#include <vector>

enum class Shape { Cube, Sphere, Cylinder, Pyramid, Ramp, Spawn, Count };
enum class Behavior { None, Rotate, Bob, Collect, Lava, Goal, Count };

const char* shapeName(Shape s);        // cesky nazev pro UI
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
    vec3        rot;                  // stupne (X, Y, Z)
    vec3        scale{1, 1, 1};
    vec3        color{0.8f, 0.8f, 0.8f};
    bool        solid = true;         // hrac do toho narazi
    bool        visible = true;
    float       checker = 0;          // sachovnice: 0 = vypnuto, 1 = pole po metru
    bool        glow = false;         // sviti
    Behavior    behavior = Behavior::None;

    // stav behem hrani (neuklada se)
    vec3  basePos;
    float baseRotY = 0;
    float time = 0;
    bool  collected = false;

    mat4 model() const;
    AABB bounds() const;   // osove zarovnany obal i pro otocene objekty
};

struct Environment {
    int   preset = 0;        // 0 den, 1 zapad slunce, 2 noc, 3 mlha
    float fog = 1.0f;        // nasobic hustoty mlhy
};

Light makeLight(const Environment& env);
const char* environmentName(int preset);
constexpr int ENV_COUNT = 4;

class Scene {
public:
    std::vector<Entity> entities;
    Environment env;
    int nextId = 1;

    Entity& add(Shape shape);                 // novy objekt s vychozim nastavenim
    Entity& addCopy(const Entity& e);         // kopie s novym id a jmenem
    int     indexOf(int id) const;
    Entity* find(int id);
    void    remove(int id);
    void    clear();
    void    makeDefault();                    // ukazkova scena pro prvni spusteni

    std::string serialize() const;
    bool        deserialize(const std::string& text);
    bool        save(const std::string& path) const;
    bool        load(const std::string& path);

    // kolize pro hrace (pevne, viditelne, nesebrane objekty krome rampy a spawnu)
    bool collides(const AABB& box) const;
    // paprsek z mysi: vraci index nejblizsiho objektu nebo -1
    int  pick(const vec3& origin, const vec3& dir, float* outDist = nullptr) const;
    const Entity* spawn() const;

private:
    std::string uniqueName(const std::string& base) const;
};

bool rayBox(const vec3& o, const vec3& d, const vec3& bmin, const vec3& bmax, float& tHit);
