// SLC Engine - scene: objects, services, lighting, saving and loading (.slc)
//
// A scene is a tree:
//   Workspace    - the 3D world; everything under it is rendered and simulated
//   Lighting     - global lighting settings (sun, sky, fog, shadows)
//   GameStorage  - objects kept out of the world; scripts can move them into Workspace
//   GUI          - 2D elements drawn on top of the game (frames, labels, buttons, images)
// Objects can be nested inside Models and Folders.
#pragma once
#include "kmath.h"
#include "renderer.h"
#include <string>
#include <vector>
#include <unordered_map>

// services: fixed ids of the top-level containers
constexpr int NO_PARENT   = 0;    // not in the tree (only while playing, e.g. a fresh Clone() in a script)
constexpr int WORKSPACE   = -1;
constexpr int LIGHTING    = -2;
constexpr int GAMESTORAGE = -3;
constexpr int GUI_SERVICE = -4;
const char* serviceName(int id);   // "Workspace", "Lighting", "GameStorage", "GUI"
inline bool isService(int id) { return id == WORKSPACE || id == LIGHTING || id == GAMESTORAGE || id == GUI_SERVICE; }

enum class Kind { Part, Model, Folder, Light, MeshPart, Script, Sound, Frame, TextLabel, TextButton, ImageLabel, Effect, Animation, TextBox, Count };

// Animations: an Animation object moves the object it is in and the objects inside that.
// A key says how far an object is from where it was placed (its rest pose) at one moment.
struct AnimKey {
    float t = 0;                       // seconds
    vec3  dpos;                        // move, in world directions
    float q[4] = {0, 0, 0, 1};         // turn (quaternion x, y, z, w), on top of the object's own rotation
    vec3  dscale{1, 1, 1};             // size multiplier
    int   ease = 1;                    // how it goes to the next key: 0 linear, 1 smooth, 2 jump
};
struct AnimTrack {
    std::string target;                // name of the object ("" = the object the Animation is in)
    std::vector<AnimKey> keys;         // sorted by time
};
struct AnimRest { int id; vec3 pos, rot, scale; };

// a 2D position or size: a fraction of the parent (scale) plus pixels (offset)
struct UDim2 {
    float sx = 0, ox = 0, sy = 0, oy = 0;
};
enum class Shape { Cube, Sphere, Cylinder, Pyramid, Ramp, Spawn, Count };
enum class Behavior { None, Rotate, Bob, Collect, Lava, Goal, Count };

const char* kindName(Kind k);          // "PART", "MODEL", ...
const char* shapeName(Shape s);        // display name for the UI
const char* behaviorName(Behavior b);

constexpr int EFFECT_PRESETS = 10;
const char* effectPresetName(int p);       // "FIRE", "SMOKE", ...
void applyEffectPreset(struct Entity& e, int p);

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
    Kind        kind = Kind::Part;
    int         parent = WORKSPACE;   // a service id or the id of another entity

    // transform (parts, mesh parts, lights)
    vec3        pos;
    vec3        rot;                  // degrees (X, Y, Z)
    vec3        scale{1, 1, 1};

    // appearance
    Shape       shape = Shape::Cube;  // parts only
    std::string mesh;                 // mesh parts: project-relative .obj path
    vec3        color{0.8f, 0.8f, 0.8f};
    std::string texture;              // project-relative image path ("" = none)
    float       texScale = 1.0f;      // texture tiles per meter (parts)
    int         material = 0;         // Material: the surface (see materialName); sets roughness / metalness when chosen
    float       roughness = 0.45f;    // 0 mirror-smooth .. 1 matte
    float       metalness = 0.0f;     // 0 .. 1 (metal)
    std::string normalMap;            // a normal map image (bumps), mapped like Texture
    float       checker = 0;          // checker: 0 = off, 1 = one-meter tiles
    bool        glow = false;
    bool        castShadow = true;
    float       transparency = 0;     // 0 = solid, 1 = invisible (Glass starts at 0.7)

    // physics and gameplay
    bool        solid = true;         // the player collides with it
    bool        visible = true;       // for lights: enabled
    Behavior    behavior = Behavior::None;

    // lights
    float       brightness = 2.0f;
    float       range = 14.0f;
    bool        spot = false;         // a spot light (a cone) instead of a point light
    float       spotAngle = 60.0f;    // width of the cone in degrees
    bool        lightShadows = true;  // the light casts shadows (the 4 closest lights with it on)

    // scripts
    std::string source;               // SLC code

    // physics: frozen objects never move by themselves; the others fall, tumble, slide and can be pushed.
    // An unfrozen Model moves as one rigid body made of its parts.
    bool        frozen = true;

    // vehicles: a Model that drives. Its parts named "Wheel..." are the wheels; the biggest other part
    // is the body (its front is its -Z side). Values like a car's handling file (G = 9.81 m/s2).
    bool        vehicle = false;
    struct VehicleCfg {
        float mass = 1400;            // kg
        float driveForce = 0.40f;     // engine pull in first gear, in G
        float topSpeed = 170;         // km/h
        int   gears = 5;
        float driveBias = 0.0f;       // 0 = rear-wheel drive, 1 = front, 0.5 = all wheels
        float brakeForce = 0.9f;      // in G
        float brakeBias = 0.6f;       // share of braking on the front wheels
        float handbrake = 0.8f;       // in G, rear wheels
        float steerLock = 35;         // degrees
        float gripMax = 1.7f;         // tire grip in G at the best slip
        float gripMin = 1.4f;         // grip in G while sliding
        float slipAngle = 10;         // degrees of tire slip with the most grip
        float stiffness = 0.8f;       // springs: 1 = the car sits halfway down its travel
        float damping = 0.45f;        // dampers: 1 = no bounce at all
        float travel = 0.25f;         // suspension length in meters
        float antiRoll = 0.3f;        // anti-roll bars: less lean in corners
        float downforce = 0.0f;       // extra grip at top speed, in G
        float rollCentre = 0.2f;       // 0 = side forces at the road (more body roll), 1 = at the center of mass
        vec3  comOffset{0, -0.2f, 0};  // center of mass, from the middle of the body
        int   mode = 0;               // 0 Normal (assisted), 1 Simulation
    } veh;

    // sounds (the file is in `audio`; `range` is how far a 3D sound is heard)
    std::string audio;
    float       volume = 0.5f;
    float       pitch = 1.0f;
    bool        looped = false;
    bool        autoplay = false;     // starts by itself when the game starts

    // GUI elements (color = background, texture = image, visible = shown)
    UDim2       gpos;
    UDim2       gsize{0, 200, 0, 50};
    vec3        anchor;               // x, y: 0..1, which point of the element sits at gpos
    float       bgAlpha = 1.0f;       // 0 = invisible background
    std::string text;
    vec3        textColor{1, 1, 1};
    float       textTransparency = 0; // 0 = solid text, 1 = invisible
    float       textSize = 2;         // a line of text is 9 * TextSize pixels tall (the pixel font: one font pixel = TextSize pixels)
    int         align = 1;            // 0 left, 1 center, 2 right
    float       border = 0;           // border width in pixels
    vec3        borderColor{0.1f, 0.1f, 0.1f};
    int         font = 0;             // 0 Pixel, 1 Sans, 2 Bold, 3 Mono, 4 Title
    int         zindex = 0;           // higher = drawn on top of its brothers and sisters
    float       grot = 0;             // rotation in degrees (children turn with it)
    bool        clipChildren = false; // children are cut off at the element's edges
    bool        scrollable = false;   // the mouse wheel scrolls the children (cuts them off too)
    float       scrollY = 0;          // how far it is scrolled, in pixels
    bool        mousePass = false;    // the mouse goes through it to what is below
    std::string placeholder;          // TextBox: grey text while empty
    bool        numbersOnly = false;  // TextBox: only digits, - and .
    bool        module = false;       // Script: runs only when another script require()s it

    // effects (particles): color = start color, glow = added light, visible = enabled
    float       rate = 20;            // particles per second
    int         burst = 0;            // particles shot out at once when the game starts
    float       lifeMin = 1, lifeMax = 1.5f;
    float       speedMin = 1, speedMax = 2;
    float       spread = 25;          // degrees around Direction (180 = every way)
    vec3        dir{0, 1, 0};
    float       fxGravity = 0;        // 1 = falls like everything else, negative = rises
    float       drag = 0;             // slows particles down
    float       sizeStart = 0.3f, sizeEnd = 0.1f;
    vec3        colorEnd{1, 1, 1};
    float       alphaStart = 1, alphaEnd = 0;
    int         look = 0;             // 0 soft, 1 square, 2 spark
    vec3        area;                 // particles start anywhere in this box (0 = one point)
    int         limit = 500;          // most particles alive at once

    // animations (looped and autoplay are shared with sounds)
    std::vector<AnimTrack> tracks;
    float       length = 2.0f;        // seconds
    float       animSpeed = 1.0f;

    // computed / play-mode state (not saved)
    bool  live = true;                // is in Workspace (directly or nested)
    vec3  basePos;
    float baseRotY = 0;
    float time = 0;
    bool  collected = false;
    vec3  vel;                        // unfrozen parts
    vec3  angVel;                     // turning speed (radians per second, world axes)
    bool  asleep = false;             // resting: not simulated until something touches it
    int   voice = 0;                  // the playing sound
    bool  animPlaying = false;        // animations
    float animTime = 0;
    std::vector<AnimRest> animRest;   // where the animated objects were when it first played

    bool isGroup() const { return kind == Kind::Model || kind == Kind::Folder; }
    bool isGui() const { return kind == Kind::Frame || kind == Kind::TextLabel || kind == Kind::TextButton || kind == Kind::ImageLabel || kind == Kind::TextBox; }
    bool hasText() const { return kind == Kind::TextLabel || kind == Kind::TextButton || kind == Kind::TextBox; }
    bool hasTransform() const { return !isGroup() && kind != Kind::Script && kind != Kind::Sound && kind != Kind::Animation && !isGui(); }
    bool isGeometry() const { return kind == Kind::Part || kind == Kind::MeshPart; }
    bool isMarker() const { return kind == Kind::Light || kind == Kind::Effect; }   // small cubes, editor only
    void localBounds(vec3& mn, vec3& mx) const;  // object space
    mat4 model() const;
    vec3 spotDirection() const;   // where a spot light points (down when not rotated)
    AABB bounds() const;   // axis-aligned world bounds, also for rotated objects
};

// Lighting service properties
struct Lighting {
    int   preset = 0;            // last applied preset: 0 day, 1 sunset, 2 night, 3 fog
    float sunYaw = 53.0f;        // compass direction of the sun (degrees)
    float sunPitch = 58.0f;      // height of the sun above the horizon (degrees)
    float sunBrightness = 1.0f;
    vec3  sunColor{1.0f, 0.95f, 0.85f};
    vec3  ambient{0.38f, 0.42f, 0.50f};
    vec3  skyTop{0.30f, 0.52f, 0.85f};
    vec3  skyHorizon{0.78f, 0.85f, 0.92f};
    vec3  fogColor{0.75f, 0.82f, 0.90f};
    float fogDensity = 0.012f;
    bool  shadows = true;
    float shadowStrength = 0.85f;
    float shadowSoftness = 0.25f;
    float sunRays = 0.5f;
    float bounceLight = 0.5f;
    float contactShadows = 0.6f;
    bool  sunDisc = true;
    // the camera's picture (post-processing)
    float exposure = 1.0f;
    float bloom = 0.6f;
    float ao = 0.8f;
    bool  reflections = true;
    float contrast = 1.05f;
    float saturation = 1.05f;
    float temperature = 0.0f;
    float vignette = 0.25f;

    vec3 sunDir() const;
    void setSunDir(const vec3& d);
};

constexpr int PRESET_COUNT = 4;
constexpr int MATERIAL_COUNT = 12;
const char* materialName(int m);              // "Plastic", "Metal", ...
int materialFromName(const std::string& n);   // -1 if unknown
void applyMaterial(Entity& e, int m);         // the material and its roughness / metalness
const char* presetName(int preset);
void applyPreset(Lighting& l, int preset);
Light makeLight(const Lighting& l);

class Scene {
    mutable std::vector<int> idx_;            // id -> position in entities (-1 = none)
    mutable size_t idxSize_ = (size_t)-1;     // entities.size() when idx_ was built
    void rebuildIndex() const;
    mutable std::unordered_map<int, std::vector<int>> children_;
    mutable size_t childCount_ = 0;
    void indexChildren() const;
public:
    std::vector<Entity> entities;
    Lighting lighting;
    float gravity = 20.0f;     // Workspace.Gravity (m/s^2)
    float drawDistance = 1000.0f;   // Workspace.DrawDistance: objects further away aren't drawn (meters)
    int nextId = 1;

    // creating
    Entity& add(Kind kind, Shape shape = Shape::Cube, int parent = WORKSPACE, bool autoName = true);
    int     duplicate(int id, int parent);   // copies the whole subtree; returns the new root id
    // a quick checksum of everything that is saved: when it doesn't change, the saved text doesn't either
    unsigned long long fingerprint() const;
    int     indexOf(int id) const;          // O(1): a lookup table from id to position, rebuilt when the list changes
    void    invalidateIndex() const { idxSize_ = (size_t)-1; childCount_ = 0; children_.clear(); }
    Entity* find(int id);
    const Entity* find(int id) const;
    void    removeTree(int id);              // removes the object and everything inside it
    void    clear();
    void    makeDefault();                   // demo scene for the first launch
    void    makeBaseplate();                 // an empty world: a floor and a player start
    void    makeMultiplayer();               // the Multiplayer Test template: shared gems, a lift, a scoreboard
    void    makePhysicsTest();               // the PHSX Test template: a car, a race track, a parkour course, crates
    // a drivable car (a vehicle Model with a body, a cabin, lights and 4 wheels), standing on `ground` (y);
    // it faces yawDeg (0 = -Z). Returns the Model's id.
    int     addCar(const vec3& at, float yawDeg = 0, int parent = WORKSPACE, const vec3& color = {0.75f, 0.1f, 0.1f});

    // hierarchy
    // Scene order. Use children() for a snapshot if the loop can mutate the hierarchy.
    const std::vector<int>& childIds(int parent) const;
    std::vector<int> children(int parent) const { return childIds(parent); }
    void  descendants(int id, std::vector<int>& out) const;
    bool  isAncestor(int ancestor, int id) const;    // is `ancestor` above `id`?
    bool  canParent(int id, int newParent) const;
    bool  setParent(int id, int newParent);          // moves to the end of the new parent
    int   rootService(int id) const;                 // which service the object lives under
    void  refresh();                                 // updates Entity::live (in Workspace or GUI)
    std::string uniqueName(const std::string& base) const;

    // saving
    std::string serialize() const;
    bool        deserialize(const std::string& text);
    bool        save(const std::string& path) const;
    bool        load(const std::string& path);

    // gameplay
    bool collides(const AABB& box, int ignore = 0) const;   // solid geometry in Workspace (except `ignore`)
    // id of a solid object in the box (0 = none)
    int  overlapping(const AABB& box, int ignore = 0) const;
    // mouse ray: index of the nearest object in Workspace or -1 (lights only when includeLights)
    int  pick(const vec3& origin, const vec3& dir, bool includeLights, float* outDist = nullptr) const;
    const Entity* spawn() const;
    std::vector<PointLight> pointLights() const;     // enabled lights in Workspace
};

bool rayBox(const vec3& o, const vec3& d, const vec3& bmin, const vec3& bmax, float& tHit);
