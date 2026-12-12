// SLC Engine - Sound objects: playing, stopping, and 3D sound for sounds inside parts
#pragma once
#include "scene.h"
#include <vector>

namespace sounds {

void play(Entity& e);          // from the start (restarts if already playing)
void stop(Entity& e);
void pause(Entity& e);
void resume(Entity& e);        // continues a paused sound, or starts it
bool playing(const Entity& e);
bool paused(const Entity& e);
float position(const Entity& e);
void setPosition(Entity& e, float seconds);

// Every frame in play mode: volume, speed and 3D position of playing sounds.
// Sounds that finished are reported in `ended`. Sounds that left Workspace / GUI stop.
void update(Scene& s, const vec3& listener, const vec3& listenerRight, std::vector<int>& ended);

// The part a sound is inside (for 3D sound), or null.
const Entity* emitter(const Scene& s, const Entity& sound);

void stopAll(Scene& s);

} // namespace sounds
