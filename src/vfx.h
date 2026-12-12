// SLC Engine - visual effects: particles shot out by Effect objects (fire, smoke, sparks, snow...)
//
// The particles are not part of the scene (they aren't saved); each Effect has its own
// particles here. They are simulated in play mode and, as a live preview, in the editor.
#pragma once
#include "renderer.h"
#include "scene.h"
#include <vector>

namespace vfx {

// Advances every enabled Effect in Workspace. With follow, Effects inside a part move with it (play mode).
void update(Scene& s, float dt, bool follow = true);
void emit(const Entity& effect, int count);   // a burst of particles now
void clear(int effectId);
void clearAll();
void restart(Scene& s);                        // forget all particles; bursts fire again
int  count(int effectId);
int  total();

// Builds the particle quads facing the camera: glowing ones and normal ones (sorted back to front).
void build(const Scene& s, const Camera& cam, std::vector<ParticleVert>& glow, std::vector<ParticleVert>& normal);

// Runs the effects for a while at once (so a picture shows them fully going).
void warm(Scene& s, float seconds);

} // namespace vfx
