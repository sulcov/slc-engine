// SLC Engine - the test recorder behind "rewind": 30 pictures of the world per second
//
// Every recorded frame keeps only what moves or changes (position, rotation, size, color,
// visibility, parent, GUI text and layout) for every object, plus the player and the lighting.
// Each object is also kept once in full, the first time it is seen, so any moment can be
// turned back into a complete scene ("keep this moment").
#pragma once
#include "scene.h"
#include <deque>
#include <string>
#include <unordered_map>
#include <vector>

struct TLObj {
    int id = 0, parent = 0;
    vec3 pos, rot, scale, color;
    bool visible = true, collected = false;
    UDim2 gpos, gsize;
    std::string text;
};

struct TLFrame {
    float time = 0;              // seconds since the test started
    std::vector<int> ids;        // all objects present, in scene order
    std::vector<TLObj> objs;     // only objects differing from their first observation
    vec3 playerPos;
    float yaw = 0, pitch = 0;
    Lighting lighting;
    float gravity = 20;
    size_t outputCount = 0;      // how many output lines existed then
};

class Timeline {
public:
    float maxSeconds = 120;      // older frames are dropped
    float interval = 1.0f / 30;  // seconds between frames

    void clear();
    // Called every game frame; records when it is time for the next frame.
    void record(const Scene& s, const vec3& playerPos, float yaw, float pitch, size_t outputCount, float dt);
    int  count() const { return (int)frames.size(); }
    const TLFrame& frame(int i) const { return frames[(size_t)i]; }
    float duration() const { return frames.empty() ? 0 : frames.back().time - frames.front().time; }
    int  frameAt(float time) const;           // the last frame at or before `time`

    // The scene as it was in a recorded frame. `base` gives the services' settings that aren't recorded.
    void rebuild(int i, const Scene& base, Scene& out) const;

    float elapsed() const { return clock; }

private:
    std::deque<TLFrame> frames;
    std::unordered_map<int, Entity> known;   // full copy of every object ever seen
    float clock = 0, next = 0;
};
