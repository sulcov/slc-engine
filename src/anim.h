// SLC Engine - animations: playing Animation objects and the math for keys
//
// An Animation sits inside a Model or a part (its "root"). Each track moves one object: the root
// itself or something inside it, found by name. Keys store how far the object is from its rest pose
// (where it was placed), so a whole animated model can be moved around and the animation still fits.
#pragma once
#include "scene.h"
#include <vector>

struct quat {
    float x = 0, y = 0, z = 0, w = 1;
};

namespace anim {

// rotations
quat fromEuler(const vec3& rotDeg);        // the engine's Rotation (degrees) -> quaternion
vec3 toEuler(const quat& q);               // and back
quat mul(const quat& a, const quat& b);
quat inverse(const quat& q);
quat slerp(quat a, quat b, float t);
quat normalized(quat q);
quat fromMatrix(const mat4& m);            // rotation part (scale removed)

// the object a track moves (0 = not found)
int  targetOf(const Scene& s, const Entity& animation, const std::string& target);
std::string targetName(const Scene& s, const Entity& animation, int objectId);   // "" for the root
// the objects an Animation may move: its root and what is inside it (with a position)
std::vector<int> movable(const Scene& s, const Entity& animation);

// the change a track makes at time t; false when the track has no keys
bool sample(const AnimTrack& tr, float t, vec3& dpos, quat& dq, vec3& dscale);

// rest poses
void captureRest(const Scene& s, const Entity& animation, std::vector<AnimRest>& out);   // every movable object
void restore(Scene& s, const std::vector<AnimRest>& rest);
// moves the objects to the pose at time t (objects without a track stay at rest)
void pose(Scene& s, const Entity& animation, const std::vector<AnimRest>& rest, float t);

// keys: stores where the object is now (compared with its rest pose) as a key at time t
void setKey(Scene& s, Entity& animation, const AnimRest& rest, float t, int ease = 1);
int  removeKeysAt(Entity& animation, float t);   // in every track; returns how many
std::vector<float> keyTimes(const Entity& animation);   // every time that has a key, sorted

// playing (in a test)
void play(Scene& s, Entity& animation);
void stop(Scene& s, Entity& animation);     // back to the first frame
void pause(Entity& animation);
void setTime(Scene& s, Entity& animation, float t);
void startAll(Scene& s);                    // the ones with Autoplay
// moves the playing ones; ids of the ones that just finished go to `finished`
void update(Scene& s, float dt, std::vector<int>& finished);
bool animates(const Scene& s, int objectId); // is a playing animation moving this object?

} // namespace anim
